#include "common.hlsli"

cbuffer Snow : register(b1)
{
    float4 points[4];   // corners of a ledge from left to right, two per register
    float  pointCount;
    float  amount;      // 0..1, how much snow has settled
    float  depth;       // height of a full layer in artwork units
    float  nearLayer;   // 1 for the few large flakes in front of the panels
    float  seed;        // shape of the drift
    float  highest;     // largest of the levels
    float2 padding;
    float4 levels[32];  // height along the ledge, as a share of the depth
};

cbuffer Pool : register(b2)
{
    float4 particles[96];  // xy position, z radius, w opacity
};

static const float  kIcicleCell = 19.0;

float2 Corner(int index)
{
    float4 pair = points[index / 2];
    return index % 2 == 0 ? pair.xy : pair.zw;
}

float SmoothNoise(float x)
{
    float cell = floor(x);
    float t = x - cell;
    return lerp(Hash(cell), Hash(cell + 1.0), t * t * (3.0 - 2.0 * t));
}

// Height of the ledge below x.
float Surface(float x)
{
    float2 from = Corner(0);
    for (int i = 1; i < (int)pointCount; ++i)
    {
        float2 to = Corner(i);
        if (x <= to.x)
        {
            return lerp(from.y, to.y, saturate((x - from.x) / max(to.x - from.x, 0.001)));
        }
        from = to;
    }
    return from.y;
}

float LevelAt(int index)
{
    index = clamp(index, 0, 127);
    return levels[index / 4][index % 4];
}

float Level(float position)
{
    // Cubic B-spline, so the samples never show as corners.
    float at = saturate(position) * 127.0;
    int index = (int)at;
    float t = at - index;
    float s = 1.0 - t;
    return (s * s * s * LevelAt(index - 1) + (3.0 * t * t * t - 6.0 * t * t + 4.0) * LevelAt(index)
            + (3.0 * s * s * s - 6.0 * s * s + 4.0) * LevelAt(index + 1) + t * t * t * LevelAt(index + 2)) / 6.0;
}

float Coverage(float signedDistance)
{
    return saturate(0.5 - signedDistance * pixelsPerUnit);
}

struct FlakeVaryings
{
    float4 position : SV_Position;
    float2 local : TEXCOORD0;
    float2 look : TEXCOORD1;  // opacity, softness
};

// Flakes start above the display and end below it, so they never appear or vanish in sight.
FlakeVaryings VsFlake(uint id : SV_VertexID, uint instance : SV_InstanceID)
{
    float index = instance + 1.0 + nearLayer * 1000.0;
    float a = Hash(index);
    float b = Hash(index + 131.3);
    float c = Hash(index + 517.9);

    float closeness = nearLayer > 0.5 ? 1.0 + b * 0.8 : c * c;
    float radius = nearLayer > 0.5 ? lerp(8.0, 15.0, b) : lerp(2.3, 8.5, closeness);
    float life = frac(Cycle(lerp(0.060, 0.140, saturate(closeness)) * lerp(0.85, 1.15, b)) + a);

    float sway = sin(6.2832 * Cycle(lerp(0.06, 0.17, b)) + index) * lerp(8.0, 30.0, saturate(closeness));
    float2 screen = float2(frac(c * 7.31 + a * 3.7) * 1.3 - 0.05 - life * 0.16, life * 1.1 - 0.05);
    float2 art = (float2(screen.x * 2.0 - 1.0, 1.0 - screen.y * 2.0) - artToClip.zw) / artToClip.xy;
    art.x += sway;
    art += parallax * motion * lerp(5.0, 30.0, saturate(closeness));

    float2 corner = float2(id & 1, id >> 1) * 2.0 - 1.0;
    FlakeVaryings o;
    o.position = ArtToClip(art + corner * radius);
    o.local = corner;
    o.look.x = nearLayer > 0.5 ? 0.20 : lerp(0.45, 0.95, b);
    o.look.x *= 1.0 - smoothstep(laneTop - 26.0, laneTop, art.y);
    o.look.y = nearLayer > 0.5 ? 1.0 : 0.6;
    return o;
}

float4 PsFlake(FlakeVaryings i) : SV_Target
{
    float r = length(i.local);
    float body = 1.0 - smoothstep(1.0 - i.look.y, 1.0, r);
    float alpha = body * i.look.x;
    return float4(lerp(kSnowLight, accent, 0.10) * alpha, alpha);
}

FlakeVaryings VsParticle(uint id : SV_VertexID, uint instance : SV_InstanceID)
{
    float4 particle = particles[instance];
    float2 corner = float2(id & 1, id >> 1) * 2.0 - 1.0;
    FlakeVaryings o;
    o.position = ArtToClip(particle.xy + corner * particle.z * step(0.001, particle.w));
    o.local = corner;
    o.look = float2(particle.w, 0.35);
    return o;
}

float4 PsSpark(FlakeVaryings i) : SV_Target
{
    float falloff = saturate(1.0 - dot(i.local, i.local));
    float core = falloff * falloff;
    return float4(lerp(accent, 1.0, core * 0.6) * core * i.look.x * 1.4, 0.0);
}

struct Varyings
{
    float4 position : SV_Position;
    float2 art : TEXCOORD0;
};

float4 Bounds(float above, float below)
{
    float2 first = Corner(0);
    float2 last = Corner((int)pointCount - 1);
    float top = first.y;
    float bottom = first.y;
    for (int i = 1; i < (int)pointCount; ++i)
    {
        top = min(top, Corner(i).y);
        bottom = max(bottom, Corner(i).y);
    }
    return float4(first.x - 12.0, top - above, last.x + 12.0, bottom + below);
}

Varyings Quad(uint id, float4 bounds)
{
    Varyings o;
    o.art = lerp(bounds.xy, bounds.zw, float2(id & 1, id >> 1));
    o.position = ArtToClip(o.art);
    return o;
}

Varyings VsDrift(uint id : SV_VertexID)
{
    return Quad(id, Bounds(depth * amount * highest * 1.1 + 34.0, 14.0));
}

// Snow resting on a ledge: a soft uneven crest and a lip that hangs over the edge.
float4 PsDrift(Varyings i) : SV_Target
{
    float2 p = i.art;
    float left = Corner(0).x;
    float along = p.x - left;  // Moves with the ledge, so snow on a dragged window keeps its shape.
    float shapeSeed = seed + 1.0;
    float right = Corner((int)pointCount - 1).x;
    float ends = saturate((p.x - left) / (depth * 1.6)) * saturate((right - p.x) / (depth * 1.6));
    float rounded = sqrt(saturate(ends * (2.0 - ends)));

    float surface = Surface(p.x);
    // Snow bridges the corners of a ledge instead of repeating them.
    float span = depth * 0.9;
    float before = Surface(p.x - span);
    float after = Surface(p.x + span);
    float slope = abs(after - before) / (2.0 * span);
    float bed = (before + after + 2.0 * surface) * 0.25;
    float bumps = 0.90 + 0.20 * SmoothNoise(along / 23.0 + shapeSeed * 7.0);
    float level = Level(along / max(right - left, 1.0));
    float height = depth * amount * level * bumps * rounded / (1.0 + slope * 1.4);
    float lip = (1.5 + 6.5 * SmoothNoise(along / 15.0 + shapeSeed * 3.0)) * saturate(amount * 1.6) * saturate(level * 1.4) * rounded;

    float crest = min(bed, surface) - height;
    // Most of the quad is air.
    [branch] if (p.y < crest - 24.0 || p.y > surface + lip + 2.0)
    {
        return 0.0;
    }
    float body = Coverage(crest - p.y) * Coverage(p.y - surface - lip) * saturate(height);
    float down = saturate((p.y - crest) / max(height + lip, 1.0));

    float grain = Hash2(floor(p * 0.9)) - 0.5;
    float3 color = lerp(kSnowLight, kSnowShade, smoothstep(0.15, 1.05, down)) + grain * 0.05;
    color += accent * (0.05 + 0.24 * down * down) * lerp(0.4, 1.0, glow);

    // Single crystals that catch the light for a moment.
    float2 cell = floor(p / 5.0);
    float chance = Hash2(cell);
    float2 offset = (frac(p / 5.0) - 0.5) * 5.0;
    float glint = pow(saturate(sin(6.2832 * Cycle(0.10 + 0.2 * frac(chance * 91.0)) + chance * 80.0)), 24.0);
    color += step(0.93, chance) * glint * exp(-dot(offset, offset) * 1.1) * 0.9;

    float halo = exp(-max(crest - p.y, 0.0) / 5.0) * step(p.y, crest) * rounded * amount * 0.10;
    return float4(color * body + accent * halo * (1.0 - body), body);
}

Varyings VsIcicles(uint id : SV_VertexID)
{
    return Quad(id, Bounds(3.0, depth + 4.0));
}

float4 PsIcicles(Varyings i) : SV_Target
{
    float2 p = i.art;
    float left = Corner(0).x;
    float right = Corner((int)pointCount - 1).x;
    float cell = floor(p.x / kIcicleCell);
    float pick = Hash(cell + 17.0);
    float center = (cell + 0.5 + (Hash(cell + 71.0) - 0.5) * 0.4) * kIcicleCell;

    float grown = saturate(amount * 1.5 - 0.3 - 0.2 * Hash(cell + 5.0));
    float length = depth * lerp(0.25, 1.0, pick * pick) * step(0.30, pick) * grown;
    float down = (p.y - Surface(center)) / max(length, 0.001);
    float width = lerp(2.2, 5.0, pick) * pow(saturate(1.0 - down), 0.8);
    float side = (p.x - center) / max(width, 0.001);

    float inside = step(left + 8.0, center) * step(center, right - 8.0) * step(1.0, length);
    float body = Coverage(abs(p.x - center) - width) * step(-0.05, down) * step(down, 1.0) * inside;
    float shine = exp(-(side + 0.35) * (side + 0.35) * 14.0);
    float rim = smoothstep(0.45, 1.0, abs(side));

    float3 color = float3(0.10, 0.20, 0.26) + accent * (0.18 + 0.30 * rim) + kSnowLight * shine * 0.65;
    float alpha = body * lerp(0.80, 0.50, saturate(down));
    return float4(color * alpha, alpha);
}
