#pragma once

#include "core/Win.h"

#include <inspectable.h>

// The part of Windows.Media.Control that the music card needs. Declared here because the generated headers are not
// available to every compiler. The order of the functions is the binary interface and must not change.
namespace costume::abi {

using Ticks = INT64;  // 100 ns

template <typename Result>
struct AsyncOperation : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE SetCompleted(IUnknown* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCompleted(IUnknown** handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(Result* result) = 0;
};

struct StreamReference : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE OpenReadAsync(AsyncOperation<IInspectable*>** operation) = 0;
};

struct MediaProperties : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetTitle(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSubtitle(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAlbumArtist(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetArtist(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAlbumTitle(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetTrackNumber(INT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetGenres(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAlbumTrackCount(INT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPlaybackType(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetThumbnail(StreamReference** value) = 0;
};

struct PlaybackControls : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE IsPlayEnabled(boolean* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsPauseEnabled(boolean* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsStopEnabled(boolean* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsRecordEnabled(boolean* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsFastForwardEnabled(boolean* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsRewindEnabled(boolean* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsNextEnabled(boolean* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsPreviousEnabled(boolean* value) = 0;
};

enum class PlaybackStatus : INT32 { Closed, Opened, Changing, Stopped, Playing, Paused };

struct PlaybackInfo : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetControls(PlaybackControls** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPlaybackStatus(PlaybackStatus* value) = 0;
};

struct TimelineProperties : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetStartTime(Ticks* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetEndTime(Ticks* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMinSeekTime(Ticks* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMaxSeekTime(Ticks* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPosition(Ticks* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetLastUpdatedTime(Ticks* value) = 0;
};

struct Session : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetSourceAppUserModelId(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetMediaPropertiesAsync(AsyncOperation<MediaProperties*>** operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetTimelineProperties(TimelineProperties** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPlaybackInfo(PlaybackInfo** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryPlayAsync(AsyncOperation<boolean>** operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryPauseAsync(AsyncOperation<boolean>** operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryStopAsync(AsyncOperation<boolean>** operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryRecordAsync(AsyncOperation<boolean>** operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryFastForwardAsync(AsyncOperation<boolean>** operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryRewindAsync(AsyncOperation<boolean>** operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE TrySkipNextAsync(AsyncOperation<boolean>** operation) = 0;
    virtual HRESULT STDMETHODCALLTYPE TrySkipPreviousAsync(AsyncOperation<boolean>** operation) = 0;
};

struct SessionManager : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetCurrentSession(Session** value) = 0;
};

struct SessionManagerStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE RequestAsync(AsyncOperation<SessionManager*>** operation) = 0;
};

inline constexpr wchar_t kSessionManagerClass[] = L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager";
inline constexpr IID kSessionManagerStaticsId{
    0x2050c4ee, 0x11a0, 0x57de, {0xae, 0xd7, 0xc9, 0x7c, 0x70, 0x33, 0x82, 0x45}};

}  // namespace costume::abi
