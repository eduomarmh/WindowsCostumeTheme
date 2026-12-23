#pragma once

#include "audio/BeatTracker.h"
#include "core/Settings.h"
#include "render/Crystal.h"
#include "render/GraphicsDevice.h"
#include "render/MusicCard.h"
#include "render/ParticlePool.h"
#include "render/SceneLayout.h"
#include "render/ShapeBaker.h"
#include "render/SnowField.h"
#include "render/TextOutliner.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace costume {

// Snow on the upper edge of a window that floats above the desktop, in pixels of the output.
struct WindowSnow {
    float left, right, top;
    float amount;       // 0..1
    std::uintptr_t id;  // Tells windows apart.
};

struct FrameInput {
    float deltaSeconds = 0;
    Point pointer;       // -1..1 on both axes, relative to the screen center.
    bool still = false;  // The frame stays on screen, so animations that lead to a final state are completed.
    float sinceLastFrame = 0;  // Real time, including pauses.
    bool pointerOnDesktop = false;  // No other window is below the pointer.
    bool clicked = false;
    SoundLevels sound;
};

// A little snow is there from the start, the rest arrives while the wallpaper is watched.
inline constexpr float kInitialSnowCover = 0.3f;

class SceneRenderer {
public:
    SceneRenderer(const GraphicsDevice& graphics, UINT width, UINT height, UINT taskbarHeight, const Settings& settings);

    void ApplySettings(const Settings& settings);
    void SetIconsVisible(bool visible) noexcept { iconsVisible_ = visible; }
    void SetButtonHovered(bool hovered) noexcept { hoverTarget_ = hovered ? 1.0f : 0.0f; }

    // Rebuilds the clock only when the displayed text differs from the given time.
    void UpdateClock(const SYSTEMTIME& now);

    void SetTrack(const Track& track) { music_.SetTrack(track); }
    MusicCard& Music() noexcept { return music_; }
    void MoveMusicCard(Point corner) noexcept { music_.MoveTo(corner, VisibleArea()); }

    // Converts pixels of the output to artwork units.
    Point ToArtwork(Point pixels) const noexcept;

    void SetWindowSnow(const std::vector<WindowSnow>& snow);
    bool Winter() const noexcept { return settings_.winter; }

    void Render(ID3D11RenderTargetView* target, const FrameInput& input);

    // Converts artwork units to pixels of the output.
    RECT ToPixels(const Box& box) const noexcept;

private:
    struct WindowPile {
        WindowSnow snow;
        SnowField field;
    };

    // An edge that catches snow, from left to right.
    struct SnowLedge {
        std::array<Point, 6> points{};
        std::size_t count = 0;
        float depth = 0;
        float amount = 1;
        float seed = 0;
        SnowField* field = nullptr;  // Icicles have none.
        bool onCard = false;         // Drawn with the music card, above everything else.

        float Height(float x) const noexcept;
    };

    struct Click {
        Point position;
        float age = 0;
        float strength = 0;
    };

    struct Neon {
        float strokeWidth;
        float glowRadius;
        float strokeGain;
        float fillGain;
        float reveal = 1.0f;
        float sweep = -1000.0f;
        float hover = 0.0f;
    };

    void CreatePipeline();
    void LoadArtwork();
    void BakeTraces();
    void BakeName();
    void BakeButton();
    BakedShape Bake(const VectorShape& shape, float range, float detail = 1.0f) const;
    VectorShape OutlineTime(const SYSTEMTIME& now, const Box& area) const;

    void Advance(const FrameInput& input);
    void UploadFrameConstants();
    void DrawBackground();
    void DrawParticles();
    void DrawFlakes(bool nearLayer);
    void DrawDrifts(const SnowLedge& ledge);
    void DrawPool(const ParticlePool& pool, ID3D11PixelShader* shader, ID3D11BlendState* blend);
    void ReactToInput(const FrameInput& input, float seconds);
    void CollectLedges();
    void BrushSnow(const FrameInput& input, float seconds);
    Box VisibleArea() const noexcept;
    float SnowShare() const noexcept;
    void DrawSnowCap(const BakedShape& shape, float strokeWidth, float height, float reveal);
    void DrawQuad(ID3D11PixelShader* shader, ID3D11BlendState* blend, const Box& rect, float range, const Neon& look,
                  ID3D11ShaderResourceView* texture);
    void DrawNeon(const BakedShape& shape, const Neon& look);
    void DrawPanel(const Box& box, float cut, float opacity, float hover, float visibility = 1.0f);
    void DrawMusicCard();

    ID3D11Device* device_;
    ID3D11DeviceContext* context_;
    UINT width_;
    UINT height_;
    UINT taskbarHeight_;
    layout::Placement placement_;

    ShaderCompiler compiler_;
    ShapeBaker baker_;
    TextOutliner text_;
    MusicCard music_;

    ComPtr<ID3D11VertexShader> sceneVertex_, particleVertex_, overlayVertex_;
    ComPtr<ID3D11VertexShader> flakeVertex_, driftVertex_, icicleVertex_, poolVertex_;
    ComPtr<ID3D11PixelShader> scenePixel_, particlePixel_, neonPixel_, tracePixel_, orbitPixel_, panelPixel_;
    ComPtr<ID3D11PixelShader> flakePixel_, driftPixel_, iciclePixel_, snowCapPixel_, sparkPixel_, coverPixel_, playerPixel_;
    ComPtr<ID3D11Buffer> frameConstants_, quadConstants_, snowConstants_, poolConstants_, patchConstants_, playerConstants_;
    ComPtr<ID3D11BlendState> additive_, premultiplied_;
    ComPtr<ID3D11SamplerState> clampSampler_, mirrorSampler_;
    ComPtr<ID3D11RasterizerState> rasterizer_;
    ComPtr<ID3D11DepthStencilState> noDepth_;
    ComPtr<ID3D11ShaderResourceView> base_, ribbons_, control_;

    BakedShape traces_, frameTrace_, name_, time_, day_, month_, buttonIcons_[2];

    Settings settings_;
    std::vector<WindowPile> windowPiles_;
    std::vector<SnowLedge> ledges_;
    SnowField nameSnow_, clockSnow_, buttonSnow_, railSnow_, musicSnow_;
    float musicSnowAmount_ = 0;
    SnowPatch letterSnow_;
    std::array<SnowField, crystal::kEdges.size()> crystalSnow_;
    ParticlePool clumps_{620.0f};
    ParticlePool sparks_{260.0f};
    std::array<Click, 4> clicks_{};
    std::size_t nextClick_ = 0;
    SoundLevels sound_;
    Point pointer_;
    float touch_ = 0;
    std::optional<Point> lastPointer_;
    std::wstring clockKey_;
    bool iconsVisible_ = true;
    double elapsed_ = 0;
    float nameAge_ = 0;
    float hover_ = 0;
    float hoverTarget_ = 0;
    float snowCover_ = kInitialSnowCover;
    Point parallax_;
};

}  // namespace costume
