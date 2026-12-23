#pragma once

#include "media/Track.h"

#include <atomic>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

namespace costume {

// Follows the player that Windows shows in its own media controls. Every call to the player happens on a thread of
// its own, because a busy player may take long to answer.
class MediaMonitor {
public:
    // The callback runs on that thread.
    explicit MediaMonitor(std::function<void()> changed);
    ~MediaMonitor();
    MediaMonitor(const MediaMonitor&) = delete;
    MediaMonitor& operator=(const MediaMonitor&) = delete;

    void Enable(bool enabled) noexcept;
    void Send(MediaCommand command) noexcept;
    Track Current() const;

private:
    void Follow() noexcept;
    std::optional<MediaCommand> TakeCommand() noexcept;
    void Publish(const Track& track);

    std::function<void()> changed_;
    UniqueHandle wake_;
    mutable std::mutex mutex_;
    Track track_;
    std::optional<MediaCommand> command_;
    std::atomic<bool> enabled_ = false;
    std::atomic<bool> stopping_ = false;
    std::thread thread_;
};

}  // namespace costume
