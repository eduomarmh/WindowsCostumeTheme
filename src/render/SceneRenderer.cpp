#include "render/SceneRenderer.h"

#include "core/Error.h"
#include "core/Resource.h"
#include "core/Text.h"
#include "resource.h"

#include <algorithm>
#include <array>
#include <cwchar>
#include <iterator>
#include <span>
#include <utility>

namespace costume {
namespace {

constexpr int kMaxParticles = 260;
constexpr int kMaxFlakes = 900;
constexpr int kMaxNearFlakes = 22;
constexpr float kSnowPileSeconds = 150.0f;
constexpr float kMusicSnowSeconds = 90.0f;
constexpr float kShakeOffSeconds = 0.35f;
constexpr float kSnowMeltSeconds = 1.6f;
constexpr float kBrushRadius = 34.0f;
constexpr float kLetterBrushRadius = 64.0f;
constexpr float kNameRevealSeconds = 2.4f;
constexpr float kSweepSpeed = 620.0f;
constexpr float kMaxDelta = 0.1f;

// 4000 pi. Every speed in the shaders completes whole turns within this time, see common.hlsli.
constexpr double kTimeWrap = 12566.370614359172;
constexpr double kSweepPeriod = kTimeWrap / 1795;  // About seven seconds.

struct FrameConstants {
    float artToClip[4];
    float artSize[2];
    float parallax[2];
    float accent[3];
    float time;
    float motion;
    float glow;
    float pixelsPerUnit;
    float particleGain;
    float laneTop;
    float bass;
    float treble;
    float touch;
    float clicks[4][4];
    float pointer[2];
    float unused[2];
};

struct QuadConstants {
    float rect[4];
    float strokeWidth, glowRadius, strokeGain, fillGain;
    float reveal, sweep, hover, range;
};

struct SnowConstants {
    float points[8][2];
    float pointCount;
    float amount;
    float depth;
    float nearLayer;
    float seed;
    float highest;
    float unused[2];
    float levels[SnowField::kSamples];
};

struct PoolConstants {
    float items[ParticlePool::kCapacity][4];
};

struct BodyConstants {
    struct {
        float x, y, turn, look;
        float shape[3], balls;
        float settled, opacity, seed, buried;
        float throwSide, armRaise, handful, unused;
    } bodies[Snowballs::kCapacity + Snowballs::kMostThrown];
    float piles[Snowballs::kCapacity][SnowPile::kColumns];
};

struct PlayerConstants {
    float bars[kSpectrumBars];
    float progress;
    float unused[3];
};

struct PatchConstants {
    float missing[SnowPatch::kRows * SnowPatch::kColumns];
};

// Paths traced over the conductors of the artwork.
VectorShape ConductorPaths() {
    VectorShape shape;
    shape.units = PathUnits::Distance;
    shape.AddPolyline({{1300, 560}, {1570, 295}, {1680, 185}, {1770, 185}, {1800, 192}, {1998, 192}, {2043, 147}});
    shape.AddPolyline({{1472, 360}, {1472, 278}, {1598, 155}, {1598, 90}});
    shape.AddPolyline({{1125, 1040}, {1195, 960}, {1515, 960}, {1740, 732}, {1860, 732}});
    shape.AddPolyline({{1185, 903}, {1490, 906}, {1690, 700}, {1765, 634}, {1900, 634}});
    return shape;
}

VectorShape NameFramePath() {
    VectorShape shape;
    shape.AddPolyline({{1561, 1346}, {1561, 1196}, {1628, 1129}, {2305, 1129}, {2336, 1113}, {2624, 1113},
                       {2660, 1148}, {2660, 1290}, {2572, 1378}, {1592, 1378}},
                      true);
    return shape;
}

// Four tiles for the desktop icons, crossed out while they are hidden.
VectorShape IconButtonGlyph(bool iconsVisible) {
    const Box& box = layout::kIconButton;
    const Point center{box.left + box.width / 2, box.top + box.height / 2};
    constexpr float kTile = 11;
    constexpr float kGap = 5;

    VectorShape shape;
    for (const float x : {-kTile - kGap / 2, kGap / 2}) {
        for (const float y : {-kTile - kGap / 2, kGap / 2}) {
            shape.AddChamferedBox({center.x + x, center.y + y, kTile, kTile}, 2);
        }
    }
    if (!iconsVisible) {
        shape.AddPolyline({{center.x - 21, center.y + 21}, {center.x + 21, center.y - 21}});
    }
    return shape;
}

std::wstring FormatDate(const SYSTEMTIME& now, const wchar_t* locale, const wchar_t* pattern) {
    wchar_t buffer[80]{};
    GetDateFormatEx(locale, 0, &now, pattern, buffer, ARRAYSIZE(buffer), nullptr);
    return buffer;
}

std::wstring FormatDigits(const SYSTEMTIME& now, const Settings& settings) {
    const int hour = settings.use24Hour ? now.wHour : (now.wHour + 11) % 12 + 1;
    wchar_t buffer[16]{};
    if (settings.showSeconds) {
        std::swprintf(buffer, ARRAYSIZE(buffer), L"%02d:%02d:%02d", hour, now.wMinute, now.wSecond);
    } else {
        std::swprintf(buffer, ARRAYSIZE(buffer), L"%02d:%02d", hour, now.wMinute);
    }
    return buffer;
}

// Edges that catch snow, from left to right.
constexpr std::array<Point, 6> kNameFrameTop{{{1561, 1196}, {1628, 1129}, {2305, 1129}, {2336, 1113}, {2624, 1113}, {2660, 1148}}};
constexpr std::array<Point, 2> kNameFrameBottom{{{1592, 1378}, {2572, 1378}}};

std::array<Point, 4> PanelTop(const Box& box, float cut) {
    return {{{box.left, box.top + cut}, {box.left + cut, box.top}, {box.Right() - cut, box.top}, {box.Right(), box.top + cut}}};
}

std::array<Point, 2> PanelBottom(const Box& box, float cut) {
    return {{{box.left + cut, box.Bottom()}, {box.Right() - cut, box.Bottom()}}};
}

float Percent(int value) { return static_cast<float>(value) / 100.0f; }

}  // namespace

SceneRenderer::SceneRenderer(const GraphicsDevice& graphics, UINT width, UINT height, UINT taskbarHeight,
                             const Settings& settings)
    : device_(graphics.Device()),
      context_(graphics.Context()),
      width_(width),
      height_(height),
      taskbarHeight_(taskbarHeight),
      placement_(layout::FitArtwork(static_cast<float>(width), static_cast<float>(height))),
      compiler_(device_),
      baker_(device_, compiler_),
      music_(device_, text_,
             [this](const VectorShape& shape, float range, float detail) { return Bake(shape, range, detail); }),
      settings_(settings),
      snowCover_(settings.winter ? kInitialSnowCover : 0.0f) {
    music_.SetEnabled(settings.showMusic);
    CreatePipeline();
    LoadArtwork();
    BakeTraces();
    BakeName();
    BakeButton();
    MoveMusicCard({static_cast<float>(settings.musicLeft), static_cast<float>(settings.musicTop)});
}

void SceneRenderer::CreatePipeline() {
    sceneVertex_ = compiler_.Vertex(IDR_SHADER_SCENE, "VsMain");
    scenePixel_ = compiler_.Pixel(IDR_SHADER_SCENE, "PsMain");
    particleVertex_ = compiler_.Vertex(IDR_SHADER_PARTICLES, "VsMain");
    particlePixel_ = compiler_.Pixel(IDR_SHADER_PARTICLES, "PsMain");
    overlayVertex_ = compiler_.Vertex(IDR_SHADER_OVERLAY, "VsMain");
    neonPixel_ = compiler_.Pixel(IDR_SHADER_OVERLAY, "PsNeon");
    tracePixel_ = compiler_.Pixel(IDR_SHADER_OVERLAY, "PsTrace");
    orbitPixel_ = compiler_.Pixel(IDR_SHADER_OVERLAY, "PsOrbit");
    panelPixel_ = compiler_.Pixel(IDR_SHADER_OVERLAY, "PsPanel");

    flakeVertex_ = compiler_.Vertex(IDR_SHADER_SNOW, "VsFlake");
    flakePixel_ = compiler_.Pixel(IDR_SHADER_SNOW, "PsFlake");
    driftVertex_ = compiler_.Vertex(IDR_SHADER_SNOW, "VsDrift");
    driftPixel_ = compiler_.Pixel(IDR_SHADER_SNOW, "PsDrift");
    icicleVertex_ = compiler_.Vertex(IDR_SHADER_SNOW, "VsIcicles");
    iciclePixel_ = compiler_.Pixel(IDR_SHADER_SNOW, "PsIcicles");
    poolVertex_ = compiler_.Vertex(IDR_SHADER_SNOW, "VsParticle");
    bodyVertex_ = compiler_.Vertex(IDR_SHADER_SNOWMEN, "VsBody");
    bodyPixel_ = compiler_.Pixel(IDR_SHADER_SNOWMEN, "PsBody");
    coverPixel_ = compiler_.Pixel(IDR_SHADER_OVERLAY, "PsCover");
    playerPixel_ = compiler_.Pixel(IDR_SHADER_OVERLAY, "PsPlayer");
    sparkPixel_ = compiler_.Pixel(IDR_SHADER_SNOW, "PsSpark");
    snowCapPixel_ = compiler_.Pixel(IDR_SHADER_OVERLAY, "PsSnowCap");

    frameConstants_ = CreateConstantBuffer<FrameConstants>(device_);
    quadConstants_ = CreateConstantBuffer<QuadConstants>(device_);
    snowConstants_ = CreateConstantBuffer<SnowConstants>(device_);
    poolConstants_ = CreateConstantBuffer<PoolConstants>(device_);
    bodyConstants_ = CreateConstantBuffer<BodyConstants>(device_);
    playerConstants_ = CreateConstantBuffer<PlayerConstants>(device_);
    patchConstants_ = CreateConstantBuffer<PatchConstants>(device_);

    CD3D11_BLEND_DESC blend(D3D11_DEFAULT);
    auto& target = blend.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.SrcBlend = target.DestBlend = D3D11_BLEND_ONE;
    // The surface stays opaque; overlays must not punch holes into its alpha channel.
    target.RenderTargetWriteMask =
        D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
    ThrowIfFailed(device_->CreateBlendState(&blend, &additive_), "CreateBlendState");
    target.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    ThrowIfFailed(device_->CreateBlendState(&blend, &premultiplied_), "CreateBlendState");

    CD3D11_SAMPLER_DESC sampler(D3D11_DEFAULT);
    ThrowIfFailed(device_->CreateSamplerState(&sampler, &clampSampler_), "CreateSamplerState");
    sampler.AddressU = sampler.AddressV = D3D11_TEXTURE_ADDRESS_MIRROR;
    ThrowIfFailed(device_->CreateSamplerState(&sampler, &mirrorSampler_), "CreateSamplerState");

    CD3D11_RASTERIZER_DESC raster(D3D11_DEFAULT);
    raster.CullMode = D3D11_CULL_NONE;
    ThrowIfFailed(device_->CreateRasterizerState(&raster, &rasterizer_), "CreateRasterizerState");

    CD3D11_DEPTH_STENCIL_DESC depth(D3D11_DEFAULT);
    depth.DepthEnable = FALSE;
    ThrowIfFailed(device_->CreateDepthStencilState(&depth, &noDepth_), "CreateDepthStencilState");
}

void SceneRenderer::LoadArtwork() {
    // Nothing is gained from textures that hold more detail than the screen can show.
    const float detail = std::min(placement_.scale, 1.0f);
    const auto sized = [detail](float share) {
        return ImageSize{static_cast<UINT>(layout::kArtWidth * detail * share),
                         static_cast<UINT>(layout::kArtHeight * detail * share)};
    };
    base_ = CreateTextureFromImage(device_, LoadEmbedded(IDR_ART_BASE), sized(1.0f));
    ribbons_ = CreateTextureFromImage(device_, LoadEmbedded(IDR_ART_RIBBONS), sized(0.7f));
    control_ = CreateTextureFromImage(device_, LoadEmbedded(IDR_ART_CONTROL), sized(0.5f));
}

BakedShape SceneRenderer::Bake(const VectorShape& shape, float range, float detail) const {
    return baker_.Bake(context_, shape, range, placement_.scale * detail);
}

void SceneRenderer::BakeTraces() {
    traces_ = Bake(ConductorPaths(), 28.0f, 0.5f);
    frameTrace_ = Bake(NameFramePath(), 28.0f, 0.5f);
}

void SceneRenderer::BakeName() {
    name_ = settings_.showName ? Bake(text_.OutlineInBox(settings_.displayName, 186.0f, layout::kNameArea), 44.0f)
                               : BakedShape{};
    nameAge_ = 0;
}

void SceneRenderer::BakeButton() {
    // Both states are kept, so a click only switches between them.
    for (const bool visible : {false, true}) {
        buttonIcons_[visible] = settings_.showIconButton ? Bake(IconButtonGlyph(visible), 16.0f) : BakedShape{};
    }
}

void SceneRenderer::ApplySettings(const Settings& settings) {
    const Settings previous = std::exchange(settings_, settings);
    music_.SetEnabled(settings.showMusic);
    if (previous.musicLeft != settings.musicLeft || previous.musicTop != settings.musicTop) {
        MoveMusicCard({static_cast<float>(settings.musicLeft), static_cast<float>(settings.musicTop)});
    }
    if (previous.displayName != settings.displayName || previous.showName != settings.showName) {
        BakeName();
    }
    if (previous.showIconButton != settings.showIconButton) {
        BakeButton();
    }
    clockKey_.clear();
}

VectorShape SceneRenderer::OutlineTime(const SYSTEMTIME& now, const Box& area) const {
    auto shape = text_.Outline(FormatDigits(now, settings_), 132.0f);
    if (!settings_.use24Hour) {
        const auto digits = shape.Bounds();
        auto suffix = text_.Outline(now.wHour < 12 ? L"AM" : L"PM", 38.0f);
        const auto ink = suffix.Bounds();
        suffix.Transform(1.0f, {digits.Right() + 18 - ink.left, digits.Bottom() - ink.Bottom()});
        shape.contours.insert(shape.contours.end(), suffix.contours.begin(), suffix.contours.end());
    }
    const auto ink = shape.Bounds();
    const float fit = std::min({1.0f, area.width / ink.width, area.height / ink.height});
    shape.Transform(fit, {area.left + (area.width - ink.width * fit) / 2 - ink.left * fit,
                          area.top + (area.height - ink.height * fit) / 2 - ink.top * fit});
    return shape;
}

void SceneRenderer::UpdateClock(const SYSTEMTIME& now) {
    if (!settings_.showClock) {
        time_ = day_ = month_ = {};
        return;
    }
    const bool arabic = settings_.clockLanguage == Language::Arabic;
    const wchar_t* locale = arabic ? L"ar-EG" : L"en-US";
    const auto day = FormatDate(now, locale, L"dddd");
    const auto month = FormatDate(now, locale, L"d MMMM yyyy");

    auto key = FormatDigits(now, settings_) + L"|" + std::to_wstring(now.wHour) + L"|" + month;
    if (key == clockKey_) {
        return;
    }
    clockKey_ = std::move(key);

    time_ = Bake(OutlineTime(now, settings_.showDate ? layout::kTimeArea : layout::kTimeAreaAlone), 30.0f, 1.5f);
    if (settings_.showDate) {
        day_ = Bake(text_.OutlineInBox(day, 34.0f, layout::kDayArea), 14.0f, 2.0f);
        month_ = Bake(text_.OutlineInBox(month, 28.0f, layout::kMonthArea), 14.0f, 2.0f);
    } else {
        day_ = month_ = {};
    }
}

RECT SceneRenderer::ToPixels(const Box& box) const noexcept {
    const auto round = [](float value) { return static_cast<LONG>(std::lround(value)); };
    return {round(box.left * placement_.scale + placement_.offset.x), round(box.top * placement_.scale + placement_.offset.y),
            round(box.Right() * placement_.scale + placement_.offset.x), round(box.Bottom() * placement_.scale + placement_.offset.y)};
}

void SceneRenderer::Advance(const FrameInput& input) {
    const float dt = std::clamp(input.deltaSeconds, 0.0f, kMaxDelta);
    elapsed_ = std::fmod(elapsed_ + dt, kTimeWrap);
    nameAge_ = input.still ? kNameRevealSeconds : nameAge_ + dt;

    if (settings_.winter) {
        snowCover_ = std::max(snowCover_, kInitialSnowCover);
        snowCover_ = std::min(snowCover_ + input.sinceLastFrame / kSnowPileSeconds, 1.0f);
    } else {
        snowCover_ = input.still ? 0.0f : std::max(snowCover_ - dt / kSnowMeltSeconds, 0.0f);
    }

    ReactToInput(input, dt);
    BrushSnow(input, dt);

    // Exponential easing gives the same speed at every frame rate.
    const float slow = 1.0f - std::exp(-dt * 3.0f);
    const float fast = 1.0f - std::exp(-dt * 12.0f);
    const Point goal = settings_.pointerParallax ? input.pointer : Point{};
    parallax_.x += (goal.x - parallax_.x) * slow;
    parallax_.y += (goal.y - parallax_.y) * slow;
    hover_ = dt > 0 ? hover_ + (hoverTarget_ - hover_) * fast : hoverTarget_;
}

void SceneRenderer::ReactToInput(const FrameInput& input, float seconds) {
    pointer_ = ToArtwork({(input.pointer.x + 1.0f) * 0.5f * static_cast<float>(width_),
                          (input.pointer.y + 1.0f) * 0.5f * static_cast<float>(height_)});

    // Short enough to stay on the beat, long enough to hide the steps between frames.
    const float follow = 1.0f - std::exp(-seconds * 28.0f);
    const SoundLevels heard = settings_.soundReactive && !input.still ? input.sound : SoundLevels{};
    sound_.bass += (heard.bass - sound_.bass) * follow;
    sound_.treble += (heard.treble - sound_.treble) * follow;
    for (std::size_t i = 0; i < kSpectrumBars; ++i) {
        sound_.bars[i] += (heard.bars[i] - sound_.bars[i]) * follow;
    }

    music_.Advance(seconds, !input.still, input.pointerOnDesktop ? std::optional(pointer_) : std::nullopt);
    const float settled = input.sinceLastFrame / kMusicSnowSeconds;
    // Carrying the card around shakes the snow off.
    musicSnowAmount_ += music_.Held() ? -seconds / kShakeOffSeconds : settled;
    musicSnowAmount_ = music_.Opacity() > 0.0f ? std::clamp(musicSnowAmount_, 0.0f, 1.0f) : 0.0f;

    const bool touching = settings_.pointerParallax && input.pointerOnDesktop;
    touch_ += ((touching ? 1.0f : 0.0f) - touch_) * (1.0f - std::exp(-seconds * 6.0f));
    for (auto& click : clicks_) {
        click.age += seconds;
    }
    sparks_.Advance(seconds);
    if (touching && input.clicked && crystal::Contains(pointer_) && !(music_.Opacity() > 0.0f && music_.Area().Contains(pointer_))) {
        constexpr int kSparksPerClick = 22;
        clicks_[nextClick_] = {pointer_, 0.0f, 1.0f};
        nextClick_ = (nextClick_ + 1) % clicks_.size();
        sparks_.Burst(pointer_, kSparksPerClick);
    }
    if (input.still) {
        // Nothing may stay lit in a picture that remains on screen for a minute.
        sound_ = {};
        touch_ = 0.0f;
        clicks_ = {};
    }
}

void SceneRenderer::UploadFrameConstants() {
    const float sx = 2.0f * placement_.scale / static_cast<float>(width_);
    const float sy = -2.0f * placement_.scale / static_cast<float>(height_);
    const Rgb accent = kAccents[static_cast<std::size_t>(settings_.accent)];

    FrameConstants frame{};
    frame.artToClip[0] = sx;
    frame.artToClip[1] = sy;
    frame.artToClip[2] = 2.0f * placement_.offset.x / static_cast<float>(width_) - 1.0f;
    frame.artToClip[3] = 1.0f - 2.0f * placement_.offset.y / static_cast<float>(height_);
    frame.artSize[0] = layout::kArtWidth;
    frame.artSize[1] = layout::kArtHeight;
    frame.parallax[0] = parallax_.x;
    frame.parallax[1] = parallax_.y;
    frame.accent[0] = accent.r;
    frame.accent[1] = accent.g;
    frame.accent[2] = accent.b;
    frame.time = static_cast<float>(elapsed_);
    frame.motion = Percent(settings_.motion);
    frame.glow = Percent(settings_.glow);
    frame.pixelsPerUnit = placement_.scale;
    frame.particleGain = 0.4f + 0.6f * frame.glow;
    const float laneTop = static_cast<float>(height_ - taskbarHeight_);
    frame.laneTop = taskbarHeight_ > 0 ? (laneTop - placement_.offset.y) / placement_.scale : 1.0e6f;
    frame.bass = sound_.bass;
    frame.treble = sound_.treble;
    frame.touch = touch_;
    frame.pointer[0] = pointer_.x;
    frame.pointer[1] = pointer_.y;
    for (std::size_t i = 0; i < clicks_.size(); ++i) {
        const float item[] = {clicks_[i].position.x, clicks_[i].position.y, clicks_[i].age, clicks_[i].strength * frame.glow};
        std::copy(std::begin(item), std::end(item), frame.clicks[i]);
    }
    UpdateBuffer(context_, frameConstants_.Get(), frame);
}

void SceneRenderer::DrawBackground() {
    ID3D11ShaderResourceView* textures[] = {base_.Get(), ribbons_.Get(), control_.Get()};
    context_->VSSetShader(sceneVertex_.Get(), nullptr, 0);
    context_->PSSetShader(scenePixel_.Get(), nullptr, 0);
    context_->PSSetShaderResources(0, ARRAYSIZE(textures), textures);
    context_->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    context_->Draw(4, 0);
}

void SceneRenderer::DrawParticles() {
    const UINT count = static_cast<UINT>(kMaxParticles * settings_.particles / 100);
    if (count == 0) {
        return;
    }
    context_->VSSetShader(particleVertex_.Get(), nullptr, 0);
    context_->PSSetShader(particlePixel_.Get(), nullptr, 0);
    context_->OMSetBlendState(additive_.Get(), nullptr, 0xFFFFFFFF);
    context_->DrawInstanced(4, count, 0, 0);
}

void SceneRenderer::DrawFlakes(bool nearLayer) {
    const int limit = nearLayer ? kMaxNearFlakes : kMaxFlakes;
    const UINT count = settings_.winter ? static_cast<UINT>(limit * settings_.snowfall / 100) : 0;
    if (count == 0) {
        return;
    }
    SnowConstants snow{};
    snow.nearLayer = nearLayer ? 1.0f : 0.0f;
    UpdateBuffer(context_, snowConstants_.Get(), snow);
    context_->VSSetShader(flakeVertex_.Get(), nullptr, 0);
    context_->PSSetShader(flakePixel_.Get(), nullptr, 0);
    context_->OMSetBlendState(premultiplied_.Get(), nullptr, 0xFFFFFFFF);
    context_->DrawInstanced(4, count, 0, 0);
}

void SceneRenderer::SetWindowSnow(const std::vector<WindowSnow>& snow) {
    std::vector<WindowPile> piles;
    piles.reserve(snow.size());
    for (const auto& window : snow) {
        const auto known = std::find_if(windowPiles_.begin(), windowPiles_.end(),
                                        [&window](const WindowPile& pile) { return pile.snow.id == window.id; });
        piles.push_back({window, known != windowPiles_.end() ? known->field : SnowField{}});
    }
    windowPiles_ = std::move(piles);
}

Point SceneRenderer::ToArtwork(Point pixels) const noexcept {
    return {(pixels.x - placement_.offset.x) / placement_.scale, (pixels.y - placement_.offset.y) / placement_.scale};
}

Box SceneRenderer::VisibleArea() const noexcept {
    const Point corner = ToArtwork({0, 0});
    const Point opposite = ToArtwork({static_cast<float>(width_), static_cast<float>(height_ - taskbarHeight_)});
    return {corner.x, corner.y, opposite.x - corner.x, opposite.y - corner.y};
}

float SceneRenderer::SnowShare() const noexcept {
    return snowCover_ * std::min(0.4f + Percent(settings_.snowfall), 1.0f);
}

void SceneRenderer::CollectLedges() {
    ledges_.clear();
    if (snowCover_ <= 0.0f) {
        return;
    }
    const auto add = [this](std::span<const Point> points, float depth, SnowField* field, float amount = 1.0f,
                            float seed = 0.0f) {
        SnowLedge ledge;
        std::copy(points.begin(), points.end(), ledge.points.begin());
        ledge.count = points.size();
        ledge.depth = depth;
        ledge.amount = amount;
        ledge.seed = seed;
        ledge.field = field;
        ledge.solid = field != nullptr;
        ledges_.push_back(ledge);
    };
    const auto flat = [this](float left, float right, float y) {
        return std::array<Point, 2>{ToArtwork({left, y}), ToArtwork({right, y})};
    };

    for (std::size_t i = 0; i < crystal::kEdges.size(); ++i) {
        auto [points, count, snow] = crystal::kEdges[i];
        for (auto& point : points) {
            const Point offset = crystal::Offset(point, static_cast<float>(elapsed_), Percent(settings_.motion), parallax_, sound_.bass);
            point = {point.x + offset.x, point.y + offset.y};
        }
        add(std::span(points).first(count), snow, &crystalSnow_[i], 1.0f, static_cast<float>(i) + 40.0f);
        ledges_.back().solid = false;  // Too steep and always in motion.
    }
    add(kNameFrameBottom, 34.0f, nullptr);
    add(kNameFrameTop, 25.0f, &nameSnow_);
    if (settings_.showClock) {
        add(PanelBottom(layout::kClockPanel, layout::kClockPanelCut), 30.0f, nullptr);
        add(PanelTop(layout::kClockPanel, layout::kClockPanelCut), 19.0f, &clockSnow_);
    }
    if (settings_.showIconButton) {
        add(PanelTop(layout::kIconButton, layout::kIconButtonCut), 10.0f, &buttonSnow_);
        ledges_.back().solid = false;
    }
    if (taskbarHeight_ > 0) {
        constexpr float kRailOffset = 5.0f;
        auto rail = flat(0.0f, static_cast<float>(width_), static_cast<float>(height_ - taskbarHeight_));
        for (auto& point : rail) {
            point.y -= kRailOffset;
        }
        add(rail, 36.0f, &railSnow_);
    }
    for (auto& [snow, field] : windowPiles_) {
        add(flat(snow.left, snow.right, snow.top), 34.0f, &field, snow.amount, static_cast<float>(snow.id % 97));
    }
    if (music_.Opacity() > 0.0f) {
        const Point offset = music_.Offset();
        const Box& home = layout::kMusicCard;
        const Box card{home.left + offset.x, home.top + offset.y, home.width, home.height};
        const float amount = musicSnowAmount_ * music_.Opacity();
        const auto first = ledges_.size();
        add(PanelBottom(card, layout::kMusicCardCut), 30.0f, nullptr, amount);
        add(PanelTop(card, layout::kMusicCardCut), 19.0f, &musicSnow_, amount, 7.0f);
        for (auto i = first; i < ledges_.size(); ++i) {
            ledges_[i].onCard = true;
        }
    }
}

// The pointer works like a small plow: it pushes snow along a ledge, and what does not fit falls off.
void SceneRenderer::BrushSnow(const FrameInput& input, float seconds) {
    CollectLedges();
    clumps_.Advance(seconds);
    letterSnow_.Settle(input.sinceLastFrame);
    for (const auto& ledge : ledges_) {
        if (ledge.field) {
            ledge.field->Settle(input.sinceLastFrame);
            ledge.Slump(SnowShare());
        }
    }

    if (!settings_.snowballs || snowCover_ <= 0.0f) {
        balls_.Clear();
    }
    balls_.Advance(seconds, ledges_, SnowShare(), VisibleArea(),
                   input.pointerOnDesktop || input.pointerOnTaskbar ? std::optional(pointer_) : std::nullopt,
                   input.pointerOnTaskbar, clumps_);

    const Point pointer = pointer_;
    const auto previous = std::exchange(lastPointer_, pointer);
    if (!previous || ledges_.empty() || seconds <= 0.0f || balls_.Carrying()) {
        return;
    }
    const Point step{pointer.x - previous->x, pointer.y - previous->y};
    const float distance = std::hypot(step.x, step.y);
    if (distance < 0.5f) {
        return;
    }

    constexpr float kStride = 10.0f;
    const int strides = std::clamp(static_cast<int>(distance / kStride), 1, 256);
    const auto along = [&](int index) {
        const float t = static_cast<float>(index) / static_cast<float>(strides);
        return Point{previous->x + step.x * t, previous->y + step.y * t};
    };

    for (const auto& ledge : ledges_) {
        if (!ledge.field) {
            continue;
        }
        const float left = ledge.points.front().x;
        const float length = ledge.points[ledge.count - 1].x - left;
        const float thinnest = ledge.depth * ledge.amount * 0.4f;
        std::optional<float> entered;
        float leaves = 0.0f;
        for (int i = 0; i <= strides; ++i) {
            const Point at = along(i);
            const float surface = ledge.Height(at.x);
            const float top = surface - std::max(ledge.Snow(at.x), thinnest) * SnowShare();
            if (at.x >= left && at.x <= left + length && at.y <= surface + 10.0f && at.y >= top - 8.0f) {
                entered = entered.value_or(at.x - left);
                leaves = at.x - left;
            }
        }
        if (entered && length > 1.0f) {
            const float fallen = ledge.field->Push(*entered, leaves, length, kBrushRadius) * ledge.amount * snowCover_;
            clumps_.Drop({left + leaves, ledge.Height(left + leaves)}, step.x / distance, fallen);
        }
    }

    if (name_) {
        for (int i = 0; i <= strides; i += 2) {
            letterSnow_.Wipe(along(i), name_.rect, kLetterBrushRadius);
        }
    }
}

void SceneRenderer::DrawDrifts(const SnowLedge& ledge) {
    SnowConstants snow{};
    for (std::size_t i = 0; i < ledge.count; ++i) {
        snow.points[i][0] = ledge.points[i].x;
        snow.points[i][1] = ledge.points[i].y;
    }
    snow.pointCount = static_cast<float>(ledge.count);
    snow.amount = SnowShare() * ledge.amount;
    snow.depth = ledge.depth;
    snow.seed = ledge.seed;
    if (ledge.field) {
        const auto& levels = ledge.field->Levels();
        const float spacing = ledge.Length() / static_cast<float>(SnowField::kSamples - 1);
        for (std::size_t i = 0; i < levels.size(); ++i) {
            snow.levels[i] = levels[i] * ledge.Shape(static_cast<float>(i) * spacing);
        }
        snow.highest = *std::max_element(std::begin(snow.levels), std::end(snow.levels));
    }
    UpdateBuffer(context_, snowConstants_.Get(), snow);
    context_->VSSetShader(ledge.field ? driftVertex_.Get() : icicleVertex_.Get(), nullptr, 0);
    context_->PSSetShader(ledge.field ? driftPixel_.Get() : iciclePixel_.Get(), nullptr, 0);
    context_->OMSetBlendState(premultiplied_.Get(), nullptr, 0xFFFFFFFF);
    context_->Draw(4, 0);
}

void SceneRenderer::DrawBodies(bool carried) {
    if (carried ? !balls_.Carried() : !balls_.Any()) {
        return;
    }
    BodyConstants constants{};
    const float opacity = settings_.winter ? 1.0f : snowCover_;
    // Heaps come last, so the balls lie in them.
    std::array<const SnowBody*, Snowballs::kCapacity> order{};
    std::transform(balls_.All().begin(), balls_.All().end(), order.begin(), [](const SnowBody& body) { return &body; });
    std::stable_partition(order.begin(), order.end(), [](const SnowBody* body) { return !body->IsHeap(); });
    for (std::size_t i = 0; i < order.size(); ++i) {
        const SnowBody& body = *order[i];
        auto& out = constants.bodies[i];
        out = {body.base.x, body.base.y, body.IsSnowman() ? body.Lean() : body.turn, body.look, {}, static_cast<float>(body.balls), body.settled,
               body.alive && carried == (&body == balls_.Carried()) ? opacity : 0.0f, body.seed, body.buried,
               body.throwSide, body.ArmRaise(), body.Handful(), 0.0f};
        if (body.IsHeap()) {
            out.shape[0] = body.pile.Width();
            out.shape[1] = body.pile.Peak();
            std::copy(body.pile.Heights().begin(), body.pile.Heights().end(), constants.piles[i]);
        } else {
            std::copy(body.radii.begin(), body.radii.end(), out.shape);
        }
    }
    for (std::size_t i = 0; i < Snowballs::kMostThrown && !carried; ++i) {
        const ThrownBall& ball = balls_.Thrown()[i];
        if (ball.alive) {
            constants.bodies[order.size() + i] = {ball.position.x, ball.position.y + ball.radius, ball.turn, 0.0f, {ball.radius}, 1.0f,
                                                  1.0f, opacity, static_cast<float>(i), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        }
    }
    UpdateBuffer(context_, bodyConstants_.Get(), constants);
    context_->VSSetConstantBuffers(2, 1, bodyConstants_.GetAddressOf());
    context_->PSSetConstantBuffers(2, 1, bodyConstants_.GetAddressOf());
    context_->VSSetShader(bodyVertex_.Get(), nullptr, 0);
    context_->PSSetShader(bodyPixel_.Get(), nullptr, 0);
    context_->OMSetBlendState(premultiplied_.Get(), nullptr, 0xFFFFFFFF);
    context_->DrawInstanced(4, static_cast<UINT>(std::size(constants.bodies)), 0, 0);
}

void SceneRenderer::DrawPool(const ParticlePool& pool, ID3D11PixelShader* shader, ID3D11BlendState* blend) {
    if (!pool.Any()) {
        return;
    }
    PoolConstants constants{};
    for (std::size_t i = 0; i < ParticlePool::kCapacity; ++i) {
        const auto& particle = pool.All()[i];
        const float item[] = {particle.position.x, particle.position.y, particle.radius, std::min(particle.life * 2.5f, 1.0f)};
        std::copy(std::begin(item), std::end(item), constants.items[i]);
    }
    UpdateBuffer(context_, poolConstants_.Get(), constants);
    context_->VSSetConstantBuffers(2, 1, poolConstants_.GetAddressOf());
    context_->VSSetShader(poolVertex_.Get(), nullptr, 0);
    context_->PSSetShader(shader, nullptr, 0);
    context_->OMSetBlendState(blend, nullptr, 0xFFFFFFFF);
    context_->DrawInstanced(4, ParticlePool::kCapacity, 0, 0);
}

void SceneRenderer::DrawSnowCap(const BakedShape& shape, float strokeWidth, float height, float reveal) {
    if (shape) {
        PatchConstants patch{};
        std::copy(letterSnow_.Missing().begin(), letterSnow_.Missing().end(), patch.missing);
        UpdateBuffer(context_, patchConstants_.Get(), patch);
        context_->PSSetConstantBuffers(2, 1, patchConstants_.GetAddressOf());
        const Neon look{strokeWidth, 0.0f, 0.0f, height * snowCover_, reveal};
        DrawQuad(snowCapPixel_.Get(), premultiplied_.Get(), shape.rect, shape.range, look, shape.texture.Get());
    }
}

void SceneRenderer::DrawQuad(ID3D11PixelShader* shader, ID3D11BlendState* blend, const Box& rect, float range,
                             const Neon& look, ID3D11ShaderResourceView* texture) {
    UpdateBuffer(context_, quadConstants_.Get(),
                 QuadConstants{{rect.left, rect.top, rect.width, rect.height},
                               look.strokeWidth, look.glowRadius, look.strokeGain, look.fillGain,
                               look.reveal, look.sweep, look.hover, range});
    context_->VSSetShader(overlayVertex_.Get(), nullptr, 0);
    context_->PSSetShader(shader, nullptr, 0);
    context_->PSSetShaderResources(0, 1, &texture);
    context_->OMSetBlendState(blend, nullptr, 0xFFFFFFFF);
    context_->Draw(4, 0);
}

void SceneRenderer::DrawNeon(const BakedShape& shape, const Neon& look) {
    if (shape) {
        DrawQuad(neonPixel_.Get(), premultiplied_.Get(), shape.rect, shape.range, look, shape.texture.Get());
    }
}

void SceneRenderer::DrawPanel(const Box& box, float cut, float opacity, float hover, float visibility) {
    constexpr float kMargin = 30;
    const Neon look{cut, 9.0f, visibility, opacity * visibility, 1.0f, 0.0f, hover};
    DrawQuad(panelPixel_.Get(), premultiplied_.Get(), box.Inflated(kMargin), kMargin, look, nullptr);
}

void SceneRenderer::DrawMusicCard() {
    const float visible = music_.Opacity();
    if (visible <= 0.0f) {
        return;
    }
    const Point offset = music_.Offset();
    const auto moved = [offset](Box box) {
        box.left += offset.x;
        box.top += offset.y;
        return box;
    };
    const auto draw = [&](const BakedShape& shape, Neon look) {
        if (shape) {
            look.strokeGain *= visible;
            look.fillGain *= visible;
            DrawQuad(neonPixel_.Get(), premultiplied_.Get(), moved(shape.rect), shape.range, look, shape.texture.Get());
        }
    };

    DrawPanel(moved(layout::kMusicCard), layout::kMusicCardCut, 0.86f, music_.Glow(), visible);
    DrawQuad(coverPixel_.Get(), premultiplied_.Get(), moved(layout::kCoverArea), 0.0f, {11.0f, 0.0f, 0.0f, visible},
             music_.Cover());
    if (!music_.Cover()) {
        draw(music_.Note(), {0.0f, 6.0f, 0.35f, 0.75f});
    }
    draw(music_.Title(), {0.0f, 4.0f, 0.30f, 0.95f});
    draw(music_.Artist(), {0.0f, 4.0f, 0.12f, 0.62f});

    PlayerConstants player{};
    std::copy(sound_.bars.begin(), sound_.bars.end(), player.bars);
    player.progress = music_.Progress();
    UpdateBuffer(context_, playerConstants_.Get(), player);
    context_->PSSetConstantBuffers(3, 1, playerConstants_.GetAddressOf());
    constexpr float kMargin = 14.0f;
    DrawQuad(playerPixel_.Get(), premultiplied_.Get(), moved(layout::kPlayerArea.Inflated(kMargin)), kMargin,
             {0.0f, 0.0f, 0.0f, visible}, nullptr);

    draw(music_.Ring(), {2.0f, 5.0f, 0.8f, 0.0f, 1.0f, -1000.0f, music_.Hover(MusicCard::kToggle)});
    for (const auto button : {MusicCard::kPrevious, MusicCard::kToggle, MusicCard::kNext}) {
        const float strength = music_.Usable(button) ? 1.0f : 0.3f;
        const float hover = music_.Hover(button);
        draw(music_.Glyph(button), {0.0f, 4.0f + 3.0f * hover, (0.30f + 0.6f * hover) * strength, 0.92f * strength, 1.0f, -1000.0f, hover});
    }
}

void SceneRenderer::Render(ID3D11RenderTargetView* target, const FrameInput& input) {
    Advance(input);
    UploadFrameConstants();

    const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(width_), static_cast<float>(height_), 0, 1};
    ID3D11Buffer* constants[] = {frameConstants_.Get(), quadConstants_.Get()};
    context_->OMSetRenderTargets(1, &target, nullptr);
    context_->OMSetDepthStencilState(noDepth_.Get(), 0);
    context_->RSSetViewports(1, &viewport);
    context_->RSSetState(rasterizer_.Get());
    context_->IASetInputLayout(nullptr);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    context_->VSSetConstantBuffers(0, ARRAYSIZE(constants), constants);
    context_->PSSetConstantBuffers(0, ARRAYSIZE(constants), constants);
    ID3D11SamplerState* samplers[] = {clampSampler_.Get(), mirrorSampler_.Get()};
    context_->PSSetSamplers(0, ARRAYSIZE(samplers), samplers);

    // Only one set of quad constants is visible to the shaders at a time.
    const auto drawSnow = [&](auto&& draw) {
        ID3D11Buffer* snow = snowConstants_.Get();
        context_->VSSetConstantBuffers(1, 1, &snow);
        context_->PSSetConstantBuffers(1, 1, &snow);
        draw();
        context_->VSSetConstantBuffers(1, 1, &constants[1]);
        context_->PSSetConstantBuffers(1, 1, &constants[1]);
    };

    DrawBackground();
    DrawQuad(tracePixel_.Get(), additive_.Get(), traces_.rect, traces_.range, {}, traces_.texture.Get());
    DrawQuad(orbitPixel_.Get(), additive_.Get(), frameTrace_.rect, frameTrace_.range, {}, frameTrace_.texture.Get());
    DrawParticles();
    drawSnow([this] { DrawFlakes(false); });

    if (settings_.showClock) {
        DrawPanel(layout::kClockPanel, layout::kClockPanelCut, 0.86f, 0.0f);
        DrawNeon(time_, {1.6f, 7.0f, 0.75f, 0.92f});
        DrawNeon(day_, {0.0f, 4.0f, 0.30f, 0.95f});
        DrawNeon(month_, {0.0f, 4.0f, 0.18f, 0.70f});
    }

    // Joined Arabic letters overlap, so they are filled instead of drawn as open tubes.
    Neon nameLook = ContainsArabic(settings_.displayName) ? Neon{1.6f, 11.0f, 0.8f, 0.9f} : Neon{4.6f, 11.0f, 1.0f, 0.0f};
    nameLook.reveal = std::min(nameAge_ / kNameRevealSeconds, 1.0f);
    nameLook.sweep = layout::kNameArea.left - 200 + static_cast<float>(std::fmod(elapsed_, kSweepPeriod)) * kSweepSpeed;
    DrawNeon(name_, nameLook);

    if (settings_.showIconButton) {
        DrawPanel(layout::kIconButton, layout::kIconButtonCut, 0.80f, hover_);
        DrawNeon(buttonIcons_[iconsVisible_], {2.2f, 4.0f, 0.85f, 0.0f, 1.0f, -1000.0f, hover_});
    }

    if (snowCover_ > 0.0f) {
        DrawSnowCap(name_, 4.6f, 9.0f, nameLook.reveal);
    }
    drawSnow([this] {
        // Snowballs pass in front of the icicles and lie in the drifts.
        const auto drawLedges = [this](bool drifts) {
            for (const auto& ledge : ledges_) {
                if (!ledge.onCard && drifts == (ledge.field != nullptr)) {
                    DrawDrifts(ledge);
                }
            }
        };
        drawLedges(false);
        DrawBodies(false);
        drawLedges(true);
    });
    // The card can be placed anywhere, so it is drawn above the rest.
    DrawMusicCard();
    drawSnow([this] {
        for (const auto& ledge : ledges_) {
            if (ledge.onCard) {
                DrawDrifts(ledge);
            }
        }
        DrawBodies(true);
        DrawPool(clumps_, flakePixel_.Get(), premultiplied_.Get());
        DrawPool(sparks_, sparkPixel_.Get(), additive_.Get());
        DrawFlakes(true);
    });

    // Flip-model swap chains need the target unbound before the next present.
    context_->OMSetRenderTargets(0, nullptr, nullptr);
}

}  // namespace costume
