#include "media/MediaMonitor.h"

#include "core/Error.h"
#include "core/Image.h"
#include "core/Text.h"
#include "media/MediaControlAbi.h"

#include <asyncinfo.h>
#include <roapi.h>
#include <shcore.h>
#include <winstring.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace costume {
namespace {

constexpr DWORD kPollMs = 1000;
constexpr DWORD kPollAfterCommandMs = 250;
constexpr DWORD kAnswerTimeoutMs = 2000;
constexpr std::size_t kMaxTextLength = 120;
constexpr ULONG kMaxCoverBytes = 12 * 1024 * 1024;
constexpr double kTicksPerSecond = 1e7;
constexpr double kJumpSeconds = 1.5;

// Players often publish the picture a moment after the title, or keep the previous one for a second.
constexpr int kCoverAttempts = 4;

template <typename Result>
bool WaitFor(abi::AsyncOperation<Result>* operation, Result* result) {
    ComPtr<IAsyncInfo> info;
    if (!operation || FAILED(operation->QueryInterface(__uuidof(IAsyncInfo), reinterpret_cast<void**>(info.GetAddressOf())))) {
        return false;
    }
    const ULONGLONG deadline = GetTickCount64() + kAnswerTimeoutMs;
    AsyncStatus status{};
    while (SUCCEEDED(info->get_Status(&status)) && status == static_cast<AsyncStatus>(0)) {
        if (GetTickCount64() > deadline) {
            info->Cancel();
            return false;
        }
        Sleep(5);
    }
    return status == static_cast<AsyncStatus>(1) && SUCCEEDED(operation->GetResults(result));
}

std::wstring TakeText(HSTRING text) {
    UINT32 length = 0;
    const wchar_t* characters = WindowsGetStringRawBuffer(text, &length);
    auto result = SanitizeName({characters, length}, kMaxTextLength);
    WindowsDeleteString(text);
    return result;
}

ComPtr<abi::SessionManager> RequestManager() {
    HSTRING_HEADER header{};
    HSTRING name = nullptr;
    ComPtr<abi::SessionManagerStatics> statics;
    ComPtr<abi::AsyncOperation<abi::SessionManager*>> operation;
    ComPtr<abi::SessionManager> manager;
    if (SUCCEEDED(WindowsCreateStringReference(abi::kSessionManagerClass, ARRAYSIZE(abi::kSessionManagerClass) - 1,
                                               &header, &name)) &&
        SUCCEEDED(RoGetActivationFactory(name, abi::kSessionManagerStaticsId,
                                         reinterpret_cast<void**>(statics.GetAddressOf()))) &&
        SUCCEEDED(statics->RequestAsync(&operation))) {
        WaitFor(operation.Get(), manager.GetAddressOf());
    }
    return manager;
}

std::vector<std::byte> ReadAll(IInspectable* source) {
    ComPtr<IStream> stream;
    std::vector<std::byte> bytes;
    if (FAILED(CreateStreamOverRandomAccessStream(source, __uuidof(IStream), reinterpret_cast<void**>(stream.GetAddressOf())))) {
        return bytes;
    }
    constexpr ULONG kChunk = 64 * 1024;
    ULONG read = 0;
    do {
        const auto used = bytes.size();
        bytes.resize(used + kChunk);
        const HRESULT result = stream->Read(bytes.data() + used, kChunk, &read);
        read = FAILED(result) ? 0 : read;
        bytes.resize(used + read);
    } while (read > 0 && bytes.size() < kMaxCoverBytes);
    return bytes;
}

std::shared_ptr<const std::vector<BYTE>> LoadCover(abi::MediaProperties* properties) {
    ComPtr<abi::StreamReference> reference;
    ComPtr<abi::AsyncOperation<IInspectable*>> operation;
    ComPtr<IInspectable> stream;
    if (FAILED(properties->GetThumbnail(&reference)) || !reference || FAILED(reference->OpenReadAsync(&operation)) ||
        !WaitFor(operation.Get(), stream.GetAddressOf()) || !stream) {
        return nullptr;
    }
    try {
        const auto file = ReadAll(stream.Get());
        return std::make_shared<const std::vector<BYTE>>(DecodeSquareImage(file, kCoverPixels));
    } catch (const HResultError&) {
        return nullptr;  // Not a picture that Windows can read.
    }
}

void ReadPlayback(abi::Session* session, Track& track) {
    ComPtr<abi::PlaybackInfo> playback;
    ComPtr<abi::PlaybackControls> controls;
    auto status = abi::PlaybackStatus::Closed;
    if (SUCCEEDED(session->GetPlaybackInfo(&playback)) && playback) {
        playback->GetPlaybackStatus(&status);
        playback->GetControls(&controls);
    }
    track.playing = status == abi::PlaybackStatus::Playing;
    boolean next = FALSE;
    boolean previous = FALSE;
    if (controls) {
        controls->IsNextEnabled(&next);
        controls->IsPreviousEnabled(&previous);
    }
    track.canSkipNext = next != FALSE;
    track.canSkipPrevious = previous != FALSE;

    ComPtr<abi::TimelineProperties> timeline;
    abi::Ticks start = 0, end = 0, position = 0, updated = 0;
    if (SUCCEEDED(session->GetTimelineProperties(&timeline)) && timeline) {
        timeline->GetStartTime(&start);
        timeline->GetEndTime(&end);
        timeline->GetPosition(&position);
        timeline->GetLastUpdatedTime(&updated);
    }
    FILETIME file{};
    GetSystemTimeAsFileTime(&file);
    const auto now = static_cast<abi::Ticks>((static_cast<ULONGLONG>(file.dwHighDateTime) << 32) | file.dwLowDateTime);
    track.measuredAt = GetTickCount64();
    track.duration = end > start ? static_cast<double>(end - start) / kTicksPerSecond : 0.0;
    // Players report the position now and then, the time that has passed since is added.
    const bool plausible = track.playing && updated > 0 && updated <= now;
    const auto passed = plausible ? now - updated : 0;
    track.position = std::clamp(static_cast<double>(position - start + passed) / kTicksPerSecond, 0.0,
                                std::max(track.duration, 0.0));
}

bool Differs(const Track& a, const Track& b) {
    return a.present != b.present || a.playing != b.playing || a.canSkipNext != b.canSkipNext ||
           a.canSkipPrevious != b.canSkipPrevious || a.title != b.title || a.artist != b.artist || a.cover != b.cover ||
           a.duration != b.duration || std::fabs(a.PositionAt(b.measuredAt) - b.position) > kJumpSeconds;
}

void Execute(abi::Session* session, const Track& track, MediaCommand command) {
    ComPtr<abi::AsyncOperation<boolean>> operation;
    switch (command) {
        case MediaCommand::Previous:
            session->TrySkipPreviousAsync(&operation);
            break;
        case MediaCommand::Next:
            session->TrySkipNextAsync(&operation);
            break;
        case MediaCommand::Toggle:
            track.playing ? session->TryPauseAsync(&operation) : session->TryPlayAsync(&operation);
            break;
    }
    boolean accepted = FALSE;
    WaitFor(operation.Get(), &accepted);
}

}  // namespace

MediaMonitor::MediaMonitor(std::function<void()> changed)
    : changed_(std::move(changed)),
      wake_(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {
    thread_ = std::thread([this] {
        if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
            Follow();
            CoUninitialize();
        }
    });
}

MediaMonitor::~MediaMonitor() {
    stopping_ = true;
    SetEvent(wake_.get());
    thread_.join();
}

void MediaMonitor::Enable(bool enabled) noexcept {
    if (enabled_.exchange(enabled) != enabled) {
        SetEvent(wake_.get());
    }
}

void MediaMonitor::Send(MediaCommand command) noexcept {
    {
        const std::lock_guard lock(mutex_);
        command_ = command;
    }
    SetEvent(wake_.get());
}

Track MediaMonitor::Current() const {
    const std::lock_guard lock(mutex_);
    return track_;
}

std::optional<MediaCommand> MediaMonitor::TakeCommand() noexcept {
    const std::lock_guard lock(mutex_);
    return std::exchange(command_, std::nullopt);
}

void MediaMonitor::Publish(const Track& track) {
    {
        const std::lock_guard lock(mutex_);
        if (!Differs(track_, track)) {
            return;
        }
        track_ = track;
    }
    changed_();
}

void MediaMonitor::Follow() noexcept {
    ComPtr<abi::SessionManager> manager;
    Track known;
    int coverAttempts = 0;
    while (!stopping_) {
        if (!enabled_) {
            WaitForSingleObject(wake_.get(), INFINITE);
            continue;
        }
        if (!manager) {
            manager = RequestManager();
        }

        Track track;
        ComPtr<abi::Session> session;
        const auto command = TakeCommand();
        if (manager && SUCCEEDED(manager->GetCurrentSession(&session)) && session) {
            if (command) {
                Execute(session.Get(), known, *command);
            }
            ComPtr<abi::AsyncOperation<abi::MediaProperties*>> operation;
            ComPtr<abi::MediaProperties> properties;
            if (SUCCEEDED(session->TryGetMediaPropertiesAsync(&operation)) &&
                WaitFor(operation.Get(), properties.GetAddressOf()) && properties) {
                HSTRING text = nullptr;
                track.title = SUCCEEDED(properties->GetTitle(&text)) ? TakeText(text) : L"";
                text = nullptr;
                track.artist = SUCCEEDED(properties->GetArtist(&text)) ? TakeText(text) : L"";
                track.present = !track.title.empty();
                ReadPlayback(session.Get(), track);

                const bool same = track.title == known.title && track.artist == known.artist;
                coverAttempts = same ? coverAttempts : 0;
                track.cover = same ? known.cover : nullptr;
                if (track.present && coverAttempts < kCoverAttempts) {
                    ++coverAttempts;
                    auto cover = LoadCover(properties.Get());
                    // An equal picture keeps its identity, so it is not uploaded again.
                    if (cover && (!track.cover || *cover != *track.cover)) {
                        track.cover = std::move(cover);
                    }
                }
            }
        } else if (manager && !session) {
            coverAttempts = 0;
        }
        known = track;
        Publish(track);
        WaitForSingleObject(wake_.get(), command ? kPollAfterCommandMs : kPollMs);
    }
}

}  // namespace costume
