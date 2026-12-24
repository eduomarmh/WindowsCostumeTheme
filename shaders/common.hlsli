cbuffer Frame : register(b0)
{
    float4 artToClip;      // xy scale, zw offset
    float2 artSize;
    float2 parallax;       // -1..1, eased pointer offset
    float3 accent;
    float  time;
    float  motion;
    float  glow;
    float  pixelsPerUnit;  // screen pixels per artwork unit
    float  particleGain;
    float  laneTop;        // where the area behind the taskbar starts, far below the artwork when there is none
    float  bass;           // 0..1, loudness of the music
    float  treble;
    float  touch;          // 0..1, the pointer is above the desktop
    float4 clicks[4];      // xy position, z seconds since the click, w strength
    float2 pointer;
    float2 unused;
};

// Kept in step with Crystal.h.
static const float2 kCore = float2(1010.0, 800.0);

static const float3 kSnowLight = float3(0.90, 0.97, 1.00);
static const float3 kSnowShade = float3(0.30, 0.45, 0.58);

// The time wraps after 4000 pi seconds. Angular speeds with at most three decimals complete a whole number of
// turns until then, and Cycle rounds repeating motion the same way, so the wrap can never be seen.
static const float  kTimeWrap = 12566.3706;

float4 ArtToClip(float2 p)
{
    return float4(p * artToClip.xy + artToClip.zw, 0.0, 1.0);
}

float Hash(float n)
{
    return frac(sin(n * 91.3458) * 47453.5453);
}

float Hash2(float2 p)
{
    return frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453);
}

float Cycle(float perSecond)
{
    return frac(time * (round(perSecond * kTimeWrap) / kTimeWrap));
}

// Ring of energy that leaves the crystal core. It starts and ends out of sight, so every beat fades in.
float Beat(float2 p)
{
    float r = length(p - kCore) / 1000.0;
    float d = (Cycle(0.15) * 3.6 - 0.8 - r) * 3.6;
    return exp(-d * d) * saturate(1.25 - r * 0.55);
}

// The artwork is lit by cyan light only. Isolating that component allows any accent color.
float3 Recolor(float3 color)
{
    float energy = max(min(color.g, color.b) - color.r, 0.0);
    return color + energy * (accent - float3(0.0, 1.0, 1.0));
}
