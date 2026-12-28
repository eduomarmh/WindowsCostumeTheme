#include "common.hlsli"

struct Body
{
    float4 place;  // xy where it touches the ground, z rolling angle or lean of a snowman, w where a snowman looks
    float4 shape;  // radii from the bottom up, or width and height of a heap; w number of balls, 0 for a heap
    float4 state;  // x settled, y opacity, z seed, w height of the snow in front of it
    float4 arm;    // x side of a throw, y how far that arm is raised, z radius of the ball in its hand
};

cbuffer Bodies : register(b2)
{
    Body bodies[18];        // The last four are thrown balls.
    float4 piles[14 * 16];  // heights of the 64 columns of every heap
};

static const float  kBallOverlap = 0.84;  // Kept in step with Snowballs.cpp.
static const float3 kCoal = float3(0.05, 0.08, 0.11);
static const float3 kTwig = float3(0.46, 0.37, 0.31);
static const float3 kCarrot = float3(1.00, 0.52, 0.20);

struct Varyings
{
    float4 position : SV_Position;
    float2 local : TEXCOORD0;  // From the point on the ground, y upwards.
    nointerpolation float4 shape : TEXCOORD1;
    nointerpolation float4 state : TEXCOORD2;
    nointerpolation float2 turnAndLook : TEXCOORD3;
    nointerpolation uint index : TEXCOORD4;
};

// Lands with a short, damped squash.
float Squash(float settled)
{
    float rest = 1.0 - settled;
    return 1.0 - 0.16 * rest * rest * cos(settled * 15.0);
}

float StackHeight(float4 shape)
{
    float height = 2.0 * shape.x;
    if (shape.w > 1.5) height += (shape.x + shape.y) * kBallOverlap - shape.x + shape.y;
    if (shape.w > 2.5) height += (shape.y + shape.z) * kBallOverlap - shape.y + shape.z;
    return height;
}

Varyings VsBody(uint id : SV_VertexID, uint instance : SV_InstanceID)
{
    Body body = bodies[instance];
    bool heap = body.shape.w < 0.5;
    float half = heap ? body.shape.x * 0.5 + 16.0 : body.shape.x * (body.shape.w > 1.5 ? 2.1 : 1.1) + 14.0;
    float top = (heap ? body.shape.y + 8.0 : StackHeight(body.shape)) * 1.12 + 12.0;

    float2 corner = float2(id & 1, id >> 1);
    Varyings o;
    o.local = float2(lerp(-half, half, corner.x), lerp(-12.0, top, corner.y)) * step(0.001, body.state.y);
    o.position = ArtToClip(body.place.xy + float2(o.local.x, -o.local.y));
    o.shape = body.shape;
    o.state = body.state;
    o.turnAndLook = body.place.zw;
    o.index = instance;
    return o;
}

float Noise(float2 p)
{
    float2 cell = floor(p);
    float2 t = p - cell;
    t = t * t * (3.0 - 2.0 * t);
    return lerp(lerp(Hash2(cell), Hash2(cell + float2(1, 0)), t.x),
                lerp(Hash2(cell + float2(0, 1)), Hash2(cell + float2(1, 1)), t.x), t.y);
}

float Coverage(float signedDistance)
{
    return saturate(0.5 - signedDistance * pixelsPerUnit);
}

float Segment(float2 p, float2 a, float2 b)
{
    float2 along = b - a;
    return length(p - a - along * saturate(dot(p - a, along) / dot(along, along)));
}

// Colors are premultiplied by their coverage.
void Paint(inout float4 image, float3 color, float alpha)
{
    image = float4(color, 1.0) * alpha + image * (1.0 - alpha);
}

// A packed ball, lit from the upper left. Its lumps turn with it, which makes the rolling visible.
void PaintBall(inout float4 image, float2 p, float2 center, float radius, float turn, float seed)
{
    float2 n = (p - center) / radius;
    float2 rolled = float2(n.x * cos(turn) - n.y * sin(turn), n.x * sin(turn) + n.y * cos(turn));
    float edge = 1.0 + 0.035 * (Noise(rolled * 2.3 + seed * 7.0) - 0.5);
    float r = length(n) / edge;
    float body = Coverage((r - 1.0) * radius);
    if (body <= 0.0)
    {
        return;
    }
    float bulge = sqrt(saturate(1.0 - r * r));
    float light = saturate(0.34 + dot(float3(n, bulge), float3(-0.36, 0.46, 0.34)));
    float2 surface = rolled * (1.5 - 0.5 * bulge);
    float lumps = Noise(surface * 3.0 + seed) * 0.5 + Noise(surface * 7.0 + seed * 3.0) * 0.5 - 0.5;
    float grain = Hash2(floor(p * 0.9) + seed) - 0.5;

    float3 color = lerp(kSnowShade, kSnowLight, smoothstep(-0.10, 0.95, light + lumps * 0.24)) + grain * 0.05;
    float shade = 1.0 - light;
    color += accent * (0.02 + 0.20 * shade * shade) * lerp(0.4, 1.0, glow);  // The same tint as the drifts.
    float rim = smoothstep(0.62, 1.0, r) * saturate(0.35 + dot(n, float2(0.55, -0.55)));
    color += accent * rim * 0.20 * lerp(0.4, 1.0, glow);
    Paint(image, color, body);
}

// The shade that a ball throws on the one below.
void ShadeNeck(inout float4 image, float2 p, float2 center, float radius)
{
    float d = length((p - center) / float2(1.0, 0.9)) - radius;
    image.rgb *= 1.0 - 0.38 * exp(-max(d, 0.0) / (radius * 0.16));
}

void PaintFace(inout float4 image, float2 p, float2 center, float radius, float look, float seed)
{
    float2 face = center + float2(look * 0.30, 0.10) * radius;
    float blink = pow(saturate(sin(6.2832 * Cycle(0.19) + seed)), 160.0);
    for (int side = -1; side <= 1; side += 2)
    {
        float2 eye = (p - face - float2(side * 0.30, 0.12) * radius) / float2(1.0, lerp(1.0, 0.12, blink));
        Paint(image, kCoal, Coverage(length(eye) - radius * 0.095));
        Paint(image, 1.0, Coverage(length(eye - float2(-0.03, 0.035) * radius) - radius * 0.030) * (1.0 - blink));
    }

    // The nose follows the look and tapers to a point.
    float direction = look >= 0.0 ? 1.0 : -1.0;
    float2 nose = p - face - float2(direction * -0.04, -0.10) * radius;
    float reach = radius * lerp(0.40, 0.72, abs(look));
    float t = saturate(nose.x * direction / reach);
    float width = radius * 0.105 * (1.0 - 0.85 * t);
    float d = length(float2(nose.x - direction * t * reach, nose.y + t * radius * 0.05)) - width;
    float3 carrot = kCarrot * (0.80 + 0.35 * saturate(nose.y / max(width, 0.01)));
    Paint(image, carrot, Coverage(d));

    for (int i = -2; i <= 2; ++i)
    {
        float2 coal = face + float2(i * 0.12, -0.36 + 0.025 * i * i) * radius;
        Paint(image, kCoal, Coverage(length(p - coal) - radius * 0.040));
    }
}

// Knitted from light, in the color of the theme.
void PaintScarf(inout float4 image, float2 p, float2 neck, float radius, float look)
{
    float2 q = p - neck;
    float sag = 0.16 * radius * (1.0 - pow(saturate(abs(q.x) / (radius * 0.85)), 2.0));
    float2 band = abs(float2(q.x, q.y + sag)) - float2(radius * 0.74, radius * 0.13);
    float d = length(max(band, 0.0)) + min(max(band.x, band.y), 0.0) - radius * 0.05;

    float side = look >= 0.0 ? -1.0 : 1.0;
    float2 tail = q - float2(side * radius * 0.36, -radius * 0.48);
    tail.x -= side * 0.18 * tail.y;
    float2 box = abs(tail) - float2(radius * 0.14, radius * 0.34);
    d = min(d, length(max(box, 0.0)) + min(max(box.x, box.y), 0.0) - radius * 0.03);

    float knit = 0.5 + 0.5 * sin((q.x + q.y * 0.6) / radius * 34.0);
    float3 color = accent * lerp(0.42, 0.80, knit) + 0.08;
    image.rgb += accent * exp(-max(d, 0.0) / (radius * 0.12)) * 0.16 * glow * image.a;
    Paint(image, color, Coverage(d));
}

void PaintArm(inout float4 image, float2 p, float2 shoulder, float side, float size, float4 arm, float seed)
{
    float wave = 0.07 * sin(6.2832 * Cycle(0.35) + side);
    float raise = side * arm.x > 0.0 ? arm.y : 0.0;
    float2 rest = float2(0.80, 0.42 + wave);
    // The raised hand is kept in step with Snowballs::Throw.
    float2 direction = lerp(rest, raise > 0.0 ? float2(0.10, 1.00) : float2(1.00, -0.10), abs(raise));
    float2 hand = shoulder + float2(side, 1.0) * direction * size;
    float2 fork = lerp(shoulder, hand, 0.68);
    float d = Segment(p, shoulder, hand);
    d = min(d, Segment(p, fork, fork + float2(side * 0.08, 0.32) * size));
    d = min(d, Segment(p, fork, fork + float2(side * 0.34, 0.02) * size));
    Paint(image, kTwig + accent * 0.10, Coverage(d - max(size * 0.040, 1.1)));
    [branch] if (raise > 0.0 && arm.z > 0.0)
    {
        PaintBall(image, p, hand, arm.z, 0.0, seed);
    }
}

float4 Snowman(float2 p, float4 shape, float look, float seed, float4 arm)
{
    bool three = shape.w > 2.5;
    float2 low = float2(0.0, shape.x);
    float2 middle = low + float2(0.0, (shape.x + shape.y) * kBallOverlap);
    float2 high = middle + float2(0.0, (shape.y + shape.z) * kBallOverlap);
    float2 chest = three ? middle : low;
    float chestRadius = three ? shape.y : shape.x;
    float2 head = three ? high : middle;
    float headRadius = three ? shape.z : shape.y;

    float4 image = 0.0;
    for (int side = -1; side <= 1; side += 2)
    {
        PaintArm(image, p, chest + float2(side * 0.80, 0.22) * chestRadius, side, chestRadius, arm, seed);
    }
    PaintBall(image, p, low, shape.x, 0.4, seed);
    if (three)
    {
        ShadeNeck(image, p, middle, shape.y);
        PaintBall(image, p, middle, shape.y, 1.7, seed + 3.0);
    }
    ShadeNeck(image, p, head, headRadius);
    for (int i = 0; i < 3; ++i)
    {
        float2 button = chest + float2(look * 0.16, 0.22 - 0.34 * i) * chestRadius;
        Paint(image, kCoal, Coverage(length(p - button) - chestRadius * 0.062));
    }
    PaintBall(image, p, head, headRadius, 2.9, seed + 6.0);
    PaintFace(image, p, head, headRadius, look, seed);
    PaintScarf(image, p, head - float2(0.0, headRadius * 0.80), headRadius, look);
    return image;
}

float Column(int pile, int index)
{
    index = clamp(index, 0, 63);
    return piles[pile * 16 + index / 4][index % 4];
}

// Smooth curve through the columns of a pile.
float Crest(int pile, float x, float width)
{
    float at = (x / width + 0.5) * 63.0;
    int index = (int)floor(at);
    float t = at - index;
    float a = Column(pile, index - 1);
    float b = Column(pile, index);
    float c = Column(pile, index + 1);
    float d = Column(pile, index + 2);
    return max(b + 0.5 * t * (c - a + t * (2.0 * a - 5.0 * b + 4.0 * c - d + t * (3.0 * (b - c) + d - a))), 0.0);
}

float4 Heap(float2 p, int pile, float2 size, float seed)
{
    if (abs(p.x) >= size.x * 0.5)
    {
        return 0.0;
    }
    float smooth = Crest(pile, p.x, size.x);
    // Small clumps along the crest. They fade out where the snow gets thin.
    float clumps = (Noise(float2(p.x / 17.0 + seed * 5.0, seed)) - 0.5) * 7.0 + (Noise(float2(p.x / 6.0 + seed, 3.5)) - 0.5) * 2.2;
    float crest = smooth + clumps * saturate(smooth / 26.0);
    float slope = (Crest(pile, p.x + 5.0, size.x) - Crest(pile, p.x - 5.0, size.x)) / 10.0;
    float body = Coverage((p.y - crest) / sqrt(1.0 + slope * slope)) * Coverage(-p.y - 3.0) * saturate(smooth - 0.5);
    float depth = max(crest - p.y, 0.0);
    float down = saturate(depth / max(size.y, 1.0));

    // Lumps below the surface are lit from the upper left like the balls they came from.
    float2 at = float2(p.x, p.y) / 34.0 + seed * 3.0;
    float2 light = float2(-0.16, 0.20);
    float relief = Noise(at) - Noise(at + light) + 0.55 * (Noise(at * 2.3) - Noise(at * 2.3 + light * 1.6));
    float lit = 0.80 + slope * 0.30 * exp(-depth / 60.0) - relief * 0.85 - down * 0.40;
    float grain = Hash2(floor(p * 0.9) + seed) - 0.5;
    float3 color = lerp(kSnowShade, kSnowLight, smoothstep(0.0, 0.85, lit)) + grain * 0.06;
    color += accent * (0.03 + 0.20 * down * down) * lerp(0.4, 1.0, glow);
    return float4(color, 1.0) * body;
}

float4 PsBody(Varyings i) : SV_Target
{
    float squash = Squash(i.state.x);
    float2 p = float2(i.local.x * sqrt(squash), i.local.y / squash);
    float seed = i.state.z;

    float4 image;
    float half;
    if (i.shape.w < 0.5)
    {
        image = Heap(i.local, i.index, i.shape.xy, seed);
        half = 0.0;
    }
    else if (i.shape.w < 1.5)
    {
        image = 0.0;
        PaintBall(image, p, float2(0.0, i.shape.x), i.shape.x, i.turnAndLook.x, seed);
        half = i.shape.x;
    }
    else
    {
        // It stands firm at the bottom and swings more the higher it gets.
        float rise = saturate(p.y / StackHeight(i.shape));
        p.x -= i.turnAndLook.x * rise * sqrt(rise) * i.shape.x * 0.34;
        image = Snowman(p, i.shape, i.turnAndLook.y, seed, bodies[i.index].arm);
        half = i.shape.x;
    }

    // Snow throws light on what stands in it, so there is no edge where both meet.
    float above = i.local.y - i.state.w;
    float merge = step(0.5, half) * step(0.5, i.state.w) * exp(-max(above, 0.0) / max(half * 0.34, 5.0));
    image.rgb = lerp(image.rgb, kSnowLight * 0.93 * image.a, merge * 0.45);

    // A soft shadow keeps the body on the ground.
    float2 ground = i.local / float2(max(half, 1.0) * 0.85, 5.0);
    float shadow = 0.42 * exp(-dot(ground, ground) * 1.4) * step(0.5, half) * step(0.5, i.state.w);
    image.a += shadow * (1.0 - image.a);
    return image * i.state.y;
}
