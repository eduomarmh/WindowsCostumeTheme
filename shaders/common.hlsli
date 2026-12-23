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
};

static const float2 kCore = float2(1010.0, 800.0);
static const float  kBeatPeriod = 5.2;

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

// Ring of energy that leaves the crystal core once per beat.
float Beat(float2 p)
{
    float r = length(p - kCore) / 1000.0;
    float d = (frac(time / kBeatPeriod) * 2.6 - r) * 3.6;
    return exp(-d * d) * saturate(1.25 - r * 0.55);
}

// The artwork is lit by cyan light only. Isolating that component allows any accent color.
float3 Recolor(float3 color)
{
    float energy = max(min(color.g, color.b) - color.r, 0.0);
    return color + energy * (accent - float3(0.0, 1.0, 1.0));
}
