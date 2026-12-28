#include "common.hlsli"

cbuffer Quad : register(b1)
{
    float4 rect;         // artwork units: left, top, width, height
    float  strokeWidth;
    float  glowRadius;
    float  strokeGain;
    float  fillGain;
    float  reveal;       // 0..1, how much of the outline has been drawn
    float  sweep;        // artwork x of the highlight
    float  hover;
    float  range;
};

Texture2D shape : register(t0);
SamplerState linearClamp : register(s0);

struct Varyings
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float2 art : TEXCOORD1;
};

Varyings VsMain(uint id : SV_VertexID)
{
    Varyings o;
    o.uv = float2(id & 1, id >> 1);
    o.art = rect.xy + o.uv * rect.zw;
    o.position = ArtToClip(o.art);
    return o;
}

float Coverage(float signedDistance)
{
    return saturate(0.5 - signedDistance * pixelsPerUnit);
}

float Bloom(float d, float radius)
{
    // Fades to exactly zero at the edge of the baked range, otherwise the quad border would show.
    float edge = saturate(1.0 - d / range);
    return exp(-d / radius) * edge * edge;
}

float4 PsNeon(Varyings i) : SV_Target
{
    float4 s = shape.Sample(linearClamp, i.uv);
    float inside = abs(s.b) > 0.5 ? 1.0 : 0.0;

    float drawn = smoothstep(0.0, 0.03, reveal * 1.04 - s.g);
    float tip = exp(-abs(reveal * 1.04 - s.g) * 60.0) * step(reveal, 0.999);

    float pulse = 0.90 + 0.10 * sin(time * 1.7) + Beat(rect.xy + rect.zw * 0.5) * 0.35 * glow;
    float toSweep = (i.art.x - sweep + (i.art.y - rect.y) * 0.35) / 46.0;
    float shine = exp(-toSweep * toSweep);

    float tube = Coverage(s.r - strokeWidth * 0.5);
    float halo = Bloom(s.r, glowRadius) * lerp(0.35, 0.75, glow);
    float light = (tube + halo * 0.8) * pulse * drawn + (tube + halo) * tip * 1.5;
    light *= strokeGain * (1.0 + hover * 0.5);

    float3 color = accent * light;
    color += lerp(accent, 1.0, 0.75) * tube * drawn * strokeGain * (0.45 + shine * 0.9 + hover * 0.2);
    color += accent * halo * shine * strokeGain * 0.6 * drawn;

    float fill = Coverage(inside > 0.5 ? -s.r : s.r) * fillGain * drawn;
    color += lerp(accent, 1.0, 0.62) * fill;

    float body = saturate(max(tube * drawn * strokeGain, fill));
    return float4(color, body * 0.85);
}

// Light packets that run along baked paths. The path position is stored in artwork units.
float4 PsTrace(Varyings i) : SV_Target
{
    float4 s = shape.Sample(linearClamp, i.uv);
    float phase = Hash(s.b + 3.0);
    float span = lerp(1500.0, 2300.0, phase);
    float head = frac(Cycle(lerp(0.13, 0.19, phase)) + phase) * span - 60.0;
    float behind = head - s.g;

    float packet = behind > 0.0 ? exp(-behind / 130.0) : exp(-behind * behind / 90.0);
    float core = exp(-s.r * s.r / 14.0);
    float halo = Bloom(s.r, 8.0);
    float light = packet * (core * 1.1 + halo * 0.55) * glow * motion;
    return float4(lerp(accent, 1.0, core * packet * 0.6) * light, 0.0);
}

// Two lights that circle a closed outline without a beginning or an end.
float4 PsOrbit(Varyings i) : SV_Target
{
    float2 size;
    shape.GetDimensions(size.x, size.y);
    float d = shape.Sample(linearClamp, i.uv).r;
    // Filtering would mix the end of the outline with its start and leave a visible seam.
    float s = shape.Load(int3(i.uv * size, 0)).g;

    float behind = frac(Cycle(0.085) - s);
    behind = min(behind, frac(behind + 0.5));
    float ahead = 0.5 - behind;
    float light = exp(-behind * 11.0) * (1.0 - exp(-behind * 160.0)) + exp(-ahead * 160.0) * 0.2;

    float core = exp(-d * d / 14.0);
    float halo = Bloom(d, 9.0);
    light *= (core * 1.2 + halo * 0.7) * lerp(0.4, 1.0, glow);
    return float4(lerp(accent, 1.0, core * light * 0.5) * light, 0.0);
}

float ChamferedBox(float2 p, float2 halfSize, float cut)
{
    p = abs(p);
    float2 d = p - halfSize;
    float box = max(d.x, d.y);
    float corner = (p.x + p.y - (halfSize.x + halfSize.y - cut)) * 0.70711;
    return max(box, corner);
}

// Dark glass display with a lit rim.
float4 PsPanel(Varyings i) : SV_Target
{
    float2 halfSize = rect.zw * 0.5 - range;
    float2 p = i.art - (rect.xy + rect.zw * 0.5);
    float d = ChamferedBox(p, halfSize, strokeWidth);

    float glass = Coverage(d);
    float rim = Coverage(abs(d + 1.5) - 1.1);
    float innerRim = Coverage(abs(d + 9.0) - 0.45);

    float angle = atan2(p.y * 2.0, p.x) / 6.2832 + 0.5;
    float turn = Cycle(0.09) - angle;
    float runner = exp(-frac(turn) * 7.0) + exp(-frac(turn + 0.5) * 7.0);
    float scan = 0.5 + 0.5 * sin(i.art.y * 1.6);
    float sheen = saturate(1.0 - abs((p.x + p.y * 0.8) / halfSize.x + 0.45) * 2.6);

    float3 body = float3(0.012, 0.020, 0.026) + accent * (0.020 + 0.010 * scan * (1.0 - scan)) + sheen * 0.012;
    body += accent * exp(d / 26.0) * 0.10 * glass * (0.7 + hover);

    float rimLight = 0.38 + runner * 0.85 * glow + hover * 0.6;
    float outside = d > 0.0 ? Bloom(d, glowRadius) * 0.22 * rimLight : 0.0;

    float alpha = glass * fillGain;
    float3 color = body * alpha + accent * (rim * rimLight + innerRim * 0.16 + outside) * strokeGain;
    return float4(color, max(alpha, rim * 0.8 * strokeGain));
}

cbuffer Patch : register(b2)
{
    float4 missing[128];  // 64 columns and 8 rows across the shape, 1 where the snow was wiped away
};

float MissingAt(int column, int row)
{
    int index = clamp(row, 0, 7) * 64 + clamp(column, 0, 63);
    return missing[index / 4][index % 4];
}

float Missing(float2 uv)
{
    float2 at = saturate(uv) * float2(63.0, 7.0);
    int2 cell = (int2)at;
    float2 t = at - cell;
    return lerp(lerp(MissingAt(cell.x, cell.y), MissingAt(cell.x + 1, cell.y), t.x),
                lerp(MissingAt(cell.x, cell.y + 1), MissingAt(cell.x + 1, cell.y + 1), t.x), t.y);
}

float Solid(float2 uv)
{
    float4 s = shape.Sample(linearClamp, uv);
    return Coverage(abs(s.b) > 0.5 ? -s.r : s.r - strokeWidth * 0.5);
}

// Thin layer of snow on everything of a shape that faces up. fillGain holds the height of the layer.
float4 PsSnowCap(Varyings i) : SV_Target
{
    float bumps = 0.78 + 0.10 * sin(i.art.x * 0.057) + 0.08 * sin(i.art.x * 0.131 + 1.3) + 0.04 * sin(i.art.x * 0.293 + 4.1);
    float height = fillGain * bumps * (1.0 - Missing(i.uv));
    float2 down = float2(0.0, 1.0 / rect.w);

    // Steps shorter than the stroke, so no gap is left between the snow and the letter.
    float below = 0.0;
    [unroll] for (int step = 1; step <= 4; ++step)
    {
        below = max(below, Solid(i.uv + down * height * step * 0.25));
    }
    float here = Solid(i.uv - down * 1.5);
    float cap = saturate(height) * below * (1.0 - here) * smoothstep(0.0, 0.03, reveal * 1.04 - shape.Sample(linearClamp, i.uv).g);
    float3 color = lerp(float3(0.90, 0.97, 1.0), accent, 0.12 + 0.25 * Solid(i.uv + down * height * 0.35));
    return float4(color * cap, cap) * 0.94;
}

float RoundedBox(float2 p, float2 halfSize, float radius)
{
    float2 d = abs(p) - halfSize + radius;
    return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - radius;
}

// Picture of an album. strokeWidth holds the corner radius and fillGain the opacity. No picture leaves a dark plate.
float4 PsCover(Varyings i) : SV_Target
{
    float2 p = i.art - rect.xy - rect.zw * 0.5;
    float d = RoundedBox(p, rect.zw * 0.5 - 1.0, strokeWidth);
    float inside = Coverage(d);
    float rim = Coverage(abs(d + 0.8) - 0.8);
    float4 picture = shape.Sample(linearClamp, i.uv);
    float3 color = picture.rgb + (1.0 - picture.a) * (float3(0.010, 0.022, 0.028) + accent * 0.03);
    color = lerp(color, accent * 0.75, rim * 0.6);
    return float4(color, 1.0) * inside * fillGain;
}

cbuffer Player : register(b3)
{
    float4 bars[9];
    float  progress;       // 0..1, negative when the length is unknown
    float3 padding;
};

// Bars of the spectrum with the position in the song below. fillGain holds the opacity.
float4 PsPlayer(Varyings i) : SV_Target
{
    static const float kBars = 36.0;
    static const float kHeight = 58.0;
    float2 size = rect.zw - 2.0 * range;
    float2 p = i.art - rect.xy - range;

    float cell = size.x / kBars;
    int index = clamp((int)floor(p.x / cell), 0, 35);
    float level = bars[index / 4][index % 4];
    float height = 2.5 + level * (kHeight - 2.5);
    float x = abs(p.x - (index + 0.5) * cell) - cell * 0.30;
    float y = max(kHeight - height - p.y, p.y - kHeight);
    float inRow = step(0.0, p.x) * step(p.x, size.x);
    float bar = Coverage(max(x, y)) * inRow;
    float around = max(max(x, y), 0.0);
    float glowing = exp(-around / 5.0) * level * 0.22 * glow * inRow * saturate(1.0 - around / range);
    float rise = saturate((kHeight - p.y) / kHeight);
    float3 color = lerp(accent * 0.80, lerp(accent, 1.0, 0.55), rise) * bar + accent * glowing * (1.0 - bar);
    float alpha = bar;

    if (progress >= 0.0)
    {
        float lineY = abs(p.y - (size.y - 5.0));
        float track = Coverage(max(lineY - 1.2, abs(p.x - size.x * 0.5) - size.x * 0.5));
        float head = size.x * progress;
        float played = Coverage(p.x - head);
        float knob = Coverage(length(float2(p.x - head, p.y - (size.y - 5.0))) - 5.0);
        color = lerp(color, accent * lerp(0.20, 0.95, played), track);
        color = lerp(color, lerp(accent, 1.0, 0.6), knob);
        alpha = max(max(alpha, track), knob);
    }
    return float4(color, alpha) * fillGain;
}
