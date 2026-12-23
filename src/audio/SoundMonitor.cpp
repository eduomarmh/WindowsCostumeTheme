#include "audio/SoundMonitor.h"

#include <audioclient.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <mmreg.h>

#include <memory>
#include <string>

#ifdef __MINGW32__
// Only declared in the headers of MinGW.
struct IAudioMeterInformation : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetPeakValue(float* peak) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMeteringChannelCount(UINT* count) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetChannelsPeakValues(UINT32 count, float* peaks) = 0;
    virtual HRESULT STDMETHODCALLTYPE QueryHardwareSupport(DWORD* mask) = 0;
};
__CRT_UUID_DECL(IAudioMeterInformation, 0xC02216F6, 0x8C67, 0x4B5B, 0x9D, 0x00, 0xD0, 0x08, 0xE7, 0x3E, 0x00, 0x64)
#endif

namespace costume {
namespace {

constexpr DWORD kPollMs = 10;
constexpr DWORD kQuietPollMs = 400;
constexpr ULONGLONG kDeviceCheckMs = 2000;
constexpr ULONGLONG kPauseMs = 60;  // Shorter gaps are only the pace of the packets.
constexpr ULONGLONG kReleaseAfterMs = 4000;
constexpr REFERENCE_TIME kBufferTime = 2'000'000;  // 200 ms in units of 100 ns
constexpr float kAudible = 0.0005f;

struct TaskMemory {
    void operator()(void* memory) const noexcept { CoTaskMemFree(memory); }
};

ComPtr<IMMDevice> DefaultOutput(IMMDeviceEnumerator* devices) {
    ComPtr<IMMDevice> device;
    if (devices) {
        devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &device);
    }
    return device;
}

std::wstring DeviceId(IMMDevice* device) {
    wchar_t* text = nullptr;
    if (!device || FAILED(device->GetId(&text))) {
        return {};
    }
    const std::unique_ptr<wchar_t, TaskMemory> owner(text);
    return text;
}

// Asking the meter needs no stream, so a silent computer can still go to sleep.
bool IsAudible(IMMDevice* device) {
    ComPtr<IAudioMeterInformation> meter;
    float peak = 0;
    return device &&
           SUCCEEDED(device->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr,
                                      reinterpret_cast<void**>(meter.GetAddressOf()))) &&
           SUCCEEDED(meter->GetPeakValue(&peak)) && peak > kAudible;
}

bool IsFloat(const WAVEFORMATEX& format) {
    if (format.wBitsPerSample != 32) {
        return false;
    }
    if (format.wFormatTag == WAVE_FORMAT_EXTENSIBLE) {
        // The first field of the sub format repeats the classic format tag.
        return reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(format).SubFormat.Data1 == WAVE_FORMAT_IEEE_FLOAT;
    }
    return format.wFormatTag == WAVE_FORMAT_IEEE_FLOAT;
}

// The mix that is sent to one output device.
class OutputStream {
public:
    static std::unique_ptr<OutputStream> Open(IMMDevice* device) {
        ComPtr<IAudioClient> client;
        if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                    reinterpret_cast<void**>(client.GetAddressOf())))) {
            return nullptr;
        }
        WAVEFORMATEX* raw = nullptr;
        if (FAILED(client->GetMixFormat(&raw))) {
            return nullptr;
        }
        const std::unique_ptr<WAVEFORMATEX, TaskMemory> format(raw);
        ComPtr<IAudioCaptureClient> capture;
        if (!IsFloat(*format) || format->nChannels == 0 ||
            FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, kBufferTime, 0,
                                      format.get(), nullptr)) ||
            FAILED(client->GetService(__uuidof(IAudioCaptureClient),
                                      reinterpret_cast<void**>(capture.GetAddressOf()))) ||
            FAILED(client->Start())) {
            return nullptr;
        }
        return std::unique_ptr<OutputStream>(
            new OutputStream(std::move(client), std::move(capture), *format, DeviceId(device)));
    }

    ~OutputStream() { client_->Stop(); }

    // Returns false when the device is gone.
    bool Read() {
        const ULONGLONG now = GetTickCount64();
        const float elapsed = static_cast<float>(now - lastRead_) / 1000.0f;
        lastRead_ = now;

        bool received = false;
        UINT32 waiting = 0;
        HRESULT result = capture_->GetNextPacketSize(&waiting);
        while (SUCCEEDED(result) && waiting > 0) {
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            result = capture_->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
            if (FAILED(result)) {
                break;
            }
            if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
                Mix(reinterpret_cast<const float*>(data), frames);
                received = true;
            }
            capture_->ReleaseBuffer(frames);
            result = capture_->GetNextPacketSize(&waiting);
        }
        if (received) {
            lastSound_ = now;
            spectrum_.Update(elapsed);
        } else if (now - lastSound_ > kPauseMs) {
            tracker_.Rest(elapsed);
            spectrum_.Rest(elapsed);
        }
        return SUCCEEDED(result);
    }

    SoundLevels Levels() const noexcept {
        auto levels = tracker_.Levels();
        levels.bars = spectrum_.Bars();
        return levels;
    }
    const std::wstring& Device() const noexcept { return device_; }
    bool SilentFor(ULONGLONG milliseconds) const noexcept { return GetTickCount64() - lastSound_ > milliseconds; }

private:
    OutputStream(ComPtr<IAudioClient> client, ComPtr<IAudioCaptureClient> capture, const WAVEFORMATEX& format,
                 std::wstring device)
        : client_(std::move(client)),
          capture_(std::move(capture)),
          channels_(format.nChannels),
          tracker_(static_cast<float>(format.nSamplesPerSec)),
          spectrum_(static_cast<float>(format.nSamplesPerSec)),
          device_(std::move(device)) {}

    void Mix(const float* samples, UINT32 frames) {
        for (UINT32 frame = 0; frame < frames; ++frame) {
            float sum = 0;
            for (UINT channel = 0; channel < channels_; ++channel) {
                sum += *samples++;
            }
            const float sample = sum / static_cast<float>(channels_);
            tracker_.Feed(sample);
            spectrum_.Feed(sample);
        }
    }

    ComPtr<IAudioClient> client_;
    ComPtr<IAudioCaptureClient> capture_;
    UINT channels_;
    BeatTracker tracker_;
    Spectrum spectrum_;
    std::wstring device_;
    ULONGLONG lastRead_ = GetTickCount64();
    ULONGLONG lastSound_ = GetTickCount64();
};

}  // namespace

SoundMonitor::SoundMonitor() : wake_(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {
    thread_ = std::thread([this] {
        if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
            Listen();
            CoUninitialize();
        }
    });
}

SoundMonitor::~SoundMonitor() {
    stopping_ = true;
    SetEvent(wake_.get());
    thread_.join();
}

void SoundMonitor::Enable(bool enabled) noexcept {
    if (enabled_.exchange(enabled) != enabled) {
        SetEvent(wake_.get());
    }
}

SoundLevels SoundMonitor::Levels() const noexcept {
    SoundLevels levels{bass_.load(std::memory_order_relaxed), treble_.load(std::memory_order_relaxed), {}};
    for (std::size_t i = 0; i < kSpectrumBars; ++i) {
        levels.bars[i] = bars_[i].load(std::memory_order_relaxed);
    }
    return levels;
}

void SoundMonitor::Publish(const SoundLevels& levels) noexcept {
    bass_.store(levels.bass, std::memory_order_relaxed);
    treble_.store(levels.treble, std::memory_order_relaxed);
    for (std::size_t i = 0; i < kSpectrumBars; ++i) {
        bars_[i].store(levels.bars[i], std::memory_order_relaxed);
    }
}

void SoundMonitor::Listen() noexcept {
    ComPtr<IMMDeviceEnumerator> devices;
    CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices));

    std::unique_ptr<OutputStream> stream;
    ULONGLONG nextDeviceCheck = 0;
    while (!stopping_) {
        DWORD wait = kPollMs;
        if (!enabled_ || !devices) {
            stream.reset();
            wait = INFINITE;
        } else if (!stream) {
            const auto device = DefaultOutput(devices.Get());
            stream = IsAudible(device.Get()) ? OutputStream::Open(device.Get()) : nullptr;
            nextDeviceCheck = GetTickCount64() + kDeviceCheckMs;
            wait = stream ? kPollMs : kQuietPollMs;
        } else {
            bool usable = stream->Read() && !stream->SilentFor(kReleaseAfterMs);
            if (usable && GetTickCount64() >= nextDeviceCheck) {
                // Headphones may have been connected in the meantime.
                nextDeviceCheck = GetTickCount64() + kDeviceCheckMs;
                usable = DeviceId(DefaultOutput(devices.Get()).Get()) == stream->Device();
            }
            if (!usable) {
                stream.reset();
            }
        }
        Publish(stream ? stream->Levels() : SoundLevels{});
        WaitForSingleObject(wake_.get(), wait);
    }
}

}  // namespace costume
