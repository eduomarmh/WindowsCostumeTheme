#include "common.hlsli"

Texture2D baseMap : register(t0);
Texture2D ribbonMap : register(t1);
Texture2D controlMap : register(t2);  // r emissive, g crystal depth, b violet, a blurred glow
SamplerState linearMirror : register(s1);

struct Varyings
{
    float4 position : SV_Position;
    float2 art : TEXCOORD0;
};

Varyings VsMain(uint id : SV_VertexID)
{
    float2 corner = float2(id & 1, id >> 1);
    Varyings o;
    o.position = float4(corner * 2.0 - 1.0, 0.0, 1.0);
    o.art = (o.position.xy - artToClip.zw) / artToClip.xy;
    return o;
}

float2 CrystalOffset(float2 p, float depth)
{
    float2 toPixel = p - kCore;
    float2 direction = toPixel / max(length(toPixel), 1.0);
    float angle = atan2(toPixel.y, toPixel.x);
    float drift = sin(time * 0.55 + angle * 3.0) * 3.4 + sin(time * 0.31) * 2.6 + bass * 7.0;
    return depth * motion * (direction * drift + parallax * float2(11.0, 7.0));
}

float RibbonOffset(float x, float phase)
{
    return sin(x * 0.0041 - time * 0.85 + phase) * 17.0 + sin(x * 0.0093 - time * 1.35 + phase * 2.3) * 7.0;
}

float3 SampleRibbon(float2 p, float weight, float phase)
{
    p.y += RibbonOffset(p.x, phase) * weight * motion * (1.0 + 0.7 * treble);
    return ribbonMap.Sample(linearMirror, p / artSize).rgb;
}

// Waves of energy that run outwards from recent clicks. xy bends the picture, z is the light.
float3 ClickWaves(float2 p)
{
    float3 result = 0.0;
    for (int i = 0; i < 4; ++i)
    {
        float2 away = p - clicks[i].xy;
        float r = length(away);
        float age = clicks[i].z;
        float front = (r - 40.0 - age * 1150.0) / (46.0 + age * 90.0);
        float wave = exp(-front * front) * clicks[i].w * exp(-age * 2.4);
        result += float3(away / max(r, 1.0) * wave * 16.0, wave);
    }
    return result;
}

float4 PsMain(Varyings i) : SV_Target
{
    float3 wave = ClickWaves(i.art);
    float2 p = i.art - wave.xy;
    float depth = controlMap.Sample(linearMirror, p / artSize).g;
    float2 uv = (p - CrystalOffset(p, depth)) / artSize;

    float3 color = baseMap.Sample(linearMirror, uv).rgb;
    float4 control = controlMap.Sample(linearMirror, uv);
    float beat = Beat(p) * glow;

    float right = smoothstep(1800.0, 2250.0, p.x);
    float left = 1.0 - smoothstep(260.0, 600.0, p.x);
    float weight = max(right, left);
    float3 ribbon = SampleRibbon(p, weight, 0.0) * 0.5 + SampleRibbon(p, weight, 2.1) * 0.5;
    ribbon *= 1.0 + 0.45 * weight;

    // Bright packets that travel along the ribbons, away from the core.
    float travel = 0.5 + 0.5 * sin(p.x * 0.0052 + p.y * 0.0016 - time * 1.9);
    ribbon *= lerp(1.0, 0.72 + 0.85 * travel * travel * travel, weight * glow);

    float shimmer = 0.5 + 0.5 * sin(time * 2.3 + p.x * 0.013 + p.y * 0.017);
    color *= 1.0 + control.r * (beat * 0.85 + shimmer * 0.10 * glow);
    color += float3(0.0, 0.85, 0.80) * control.a * (beat * 0.30 + 0.035 * glow);

    // Music lights the core and reaches the outer edges with every beat.
    float fromCore = length(p - kCore) / 1000.0;
    float pulse = bass * glow * (0.25 + 1.1 * exp(-fromCore * fromCore * 3.0));
    color *= 1.0 + control.r * pulse * 0.7;
    color += float3(0.0, 0.85, 0.80) * control.a * pulse * 0.34;
    ribbon *= 1.0 + weight * glow * (0.32 * bass + 0.22 * treble);

    // The pointer works like a lamp, and a click sends its light across the crystal.
    float2 toPointer = (p - pointer) / 190.0;
    float lamp = exp(-dot(toPointer, toPointer)) * touch;
    float light = lamp + wave.z * 2.4;
    color *= 1.0 + lamp * 0.55 + control.r * light * 1.3;
    color += float3(0.0, 0.85, 0.80) * light * (control.a * 0.34 + 0.012);

    float swirl = 0.5 + 0.5 * sin(time * 0.9 + p.x * 0.011 - p.y * 0.007);
    color += float3(0.26, 0.05, 0.42) * control.b * swirl * glow * 0.8;

    color = Recolor(color + ribbon);

    float2 centered = saturate(p / artSize) - 0.5;
    color *= 1.0 - dot(centered, centered) * 0.35;

    // Displays that are much wider or taller than the artwork show a mirrored continuation that fades away.
    float2 outside = max(max(-p, p - artSize), 0.0);
    color *= exp(-(outside.x / 420.0 + outside.y / 140.0));
    // Calm lane behind the taskbar, closed by a rail of light.
    float lane = smoothstep(laneTop - 70.0, laneTop + 6.0, p.y);
    color *= 1.0 - 0.80 * lane;
    float toRail = p.y - (laneTop - 5.0);
    float across = (p.x * artToClip.x + artToClip.z) * 0.5 + 0.5;
    float ends = saturate(across * 5.0) * saturate((1.0 - across) * 5.0);
    float runner = frac(Cycle(0.055) - across);
    float rail = 0.30 + 0.9 * glow * exp(-runner * 7.0) * (1.0 - exp(-runner * 90.0));
    color += accent * rail * ends * (exp(-toRail * toRail / 1.6) + 0.16 * exp(-abs(toRail) / 9.0));

    color += (Hash2(i.position.xy) - 0.5) / 255.0;
    return float4(color, 1.0);
}
