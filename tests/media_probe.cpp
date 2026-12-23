// Plays the part of a music player and checks that the media monitor sees its song and that the buttons reach it.
//   media_probe <picture>             runs the checks
//   media_probe <picture> <seconds>   only plays, for tests of the whole program

#include "media/MediaMonitor.h"

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Playback.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Storage.Streams.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

using namespace std::chrono_literals;
using namespace winrt::Windows::Media;
using namespace winrt::Windows::Storage::Streams;

namespace {

RandomAccessStreamReference LoadPicture(const char* path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    const InMemoryRandomAccessStream stream;
    const DataWriter writer(stream);
    writer.WriteBytes(bytes);
    writer.StoreAsync().get();
    writer.DetachStream();
    stream.Seek(0);
    return RandomAccessStreamReference::CreateFromStream(stream);
}

template <typename Condition>
bool Eventually(const char* what, Condition&& condition) {
    for (int i = 0; i < 100; ++i) {
        if (condition()) {
            std::printf("%s: yes\n", what);
            return true;
        }
        std::this_thread::sleep_for(100ms);
    }
    std::printf("%s: is not true\n", what);
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        return 2;
    }
    winrt::init_apartment();

    const Playback::MediaPlayer player;
    player.CommandManager().IsEnabled(false);
    const auto controls = player.SystemMediaTransportControls();
    controls.IsEnabled(true);
    controls.IsPlayEnabled(true);
    controls.IsPauseEnabled(true);
    controls.IsNextEnabled(true);

    std::atomic<int> pauses = 0;
    std::atomic<int> skips = 0;
    controls.ButtonPressed([&](const SystemMediaTransportControls& sender, const auto& event) {
        if (event.Button() == SystemMediaTransportControlsButton::Pause) {
            ++pauses;
            std::puts("Pause was pressed");
            std::fflush(stdout);
            sender.PlaybackStatus(MediaPlaybackStatus::Paused);
        } else if (event.Button() == SystemMediaTransportControlsButton::Next) {
            ++skips;
        }
    });

    const auto display = controls.DisplayUpdater();
    display.Type(MediaPlaybackType::Music);
    display.MusicProperties().Title(L"Probe song");
    display.MusicProperties().Artist(L"Probe artist");
    display.Thumbnail(LoadPicture(argv[1]));
    display.Update();
    SystemMediaTransportControlsTimelineProperties timeline;
    timeline.EndTime(200s);
    timeline.MaxSeekTime(200s);
    timeline.Position(50s);
    controls.UpdateTimelineProperties(timeline);
    controls.PlaybackStatus(MediaPlaybackStatus::Playing);

    if (argc > 2) {
        std::this_thread::sleep_for(std::chrono::seconds(std::atoi(argv[2])));
        return 0;
    }

    std::atomic<int> changes = 0;
    costume::MediaMonitor monitor([&changes] { ++changes; });
    monitor.Enable(true);

    bool passed = Eventually("The song is found", [&] {
        const auto track = monitor.Current();
        return track.present && track.title == L"Probe song" && track.artist == L"Probe artist";
    });
    passed &= Eventually("The picture is loaded", [&] {
        const auto cover = monitor.Current().cover;
        return cover && cover->size() == costume::kCoverPixels * costume::kCoverPixels * 4;
    });
    const auto track = monitor.Current();
    std::printf("playing %d next %d previous %d position %.1f of %.1f changes %d\n", track.playing, track.canSkipNext,
                track.canSkipPrevious, track.PositionAt(GetTickCount64()), track.duration, changes.load());
    passed &= track.playing && track.canSkipNext && !track.canSkipPrevious && track.duration == 200.0;
    passed &= track.PositionAt(GetTickCount64()) >= 49.0 && track.PositionAt(GetTickCount64()) < 80.0;

    monitor.Send(costume::MediaCommand::Next);
    passed &= Eventually("The next button reaches the player", [&] { return skips == 1; });
    monitor.Send(costume::MediaCommand::Toggle);
    passed &= Eventually("The pause button reaches the player", [&] { return pauses == 1; });
    passed &= Eventually("The pause is noticed", [&] { return !monitor.Current().playing; });
    std::puts(passed ? "The music card keeps working" : "The music card is not working");
    return passed ? 0 : 1;
}
