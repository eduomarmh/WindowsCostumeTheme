#include "common.hlsli"

struct Varyings
{
    float4 position : SV_Position;
    float2 local : TEXCOORD0;
    float  light : TEXCOORD1;
};

// Every particle is a pure function of its index and the time, so nothing is simulated on the CPU.
Varyings VsMain(uint id : SV_VertexID, uint instance : SV_InstanceID)
{
    float seed = instance + 1.0;
    float a = Hash(seed);
    float b = Hash(seed + 311.7);
    float c = Hash(seed + 742.1);
    float life = frac(Cycle(lerp(0.025, 0.07, b)) + c);

    float2 center;
    if (instance % 3 == 0)
    {
        // Sparks thrown out of the core.
        float angle = a * 6.2832;
        center = kCore + float2(cos(angle), sin(angle) * 0.8) * (120.0 + life * (500.0 + 700.0 * b));
    }
    else
    {
        // Dust that drifts across the scene with the ribbons.
        center.x = (a * 1.2 - 0.1 + life * 0.16) * artSize.x;
        center.y = (b - life * 0.08) * artSize.y + sin(time * 0.7 + seed) * 14.0;
    }

    float nearness = c * c;
    float radius = lerp(2.6, 7.0, nearness);
    center += parallax * motion * lerp(4.0, 22.0, nearness);

    float2 corner = float2(id & 1, id >> 1) * 2.0 - 1.0;
    Varyings o;
    o.position = ArtToClip(center + corner * radius);
    o.local = corner;
    float twinkle = 0.65 + 0.35 * sin(6.2832 * Cycle(lerp(0.24, 0.64, a)) + seed);
    o.light = sin(life * 3.1416) * twinkle * lerp(0.35, 0.9, b) * particleGain * (1.0 + 0.8 * treble);
    return o;
}

float4 PsMain(Varyings i) : SV_Target
{
    float falloff = saturate(1.0 - dot(i.local, i.local));
    float core = falloff * falloff * falloff;
    return float4(lerp(accent, 1.0, core * 0.55) * core * i.light, 0.0);
}
