// Converts vector outlines into a texture that stores, per texel:
//   r  distance to the nearest outline, in artwork units
//   g  position along that outline
//   b  winding number for filled shapes, or the outline tag for open ones
cbuffer Bake : register(b0)
{
    float4 toClip;   // xy scale, zw offset
    float  range;    // largest distance that is recorded
};

struct Segment
{
    float2 a : A;
    float2 b : B;
    float2 along : ALONG;
    float  tag : TAG;
    uint   id : SV_VertexID;
};

struct Varyings
{
    float4 position : SV_Position;
    float2 p : TEXCOORD0;
    nointerpolation float4 ends : TEXCOORD1;
    nointerpolation float3 path : TEXCOORD2;
};

Varyings VsOutline(Segment s)
{
    float2 axis = s.b - s.a;
    float len = max(length(axis), 1e-4);
    axis /= len;
    float2 normal = float2(-axis.y, axis.x);
    float2 corner = float2(s.id & 1, s.id >> 1);

    Varyings o;
    o.p = s.a + axis * lerp(-range, len + range, corner.x) + normal * lerp(-range, range, corner.y);
    o.position = float4(o.p * toClip.xy + toClip.zw, 0.0, 1.0);
    o.ends = float4(s.a, s.b);
    o.path = float3(s.along, s.tag);
    return o;
}

struct OutlineTexel
{
    float4 value : SV_Target;
    float  depth : SV_Depth;  // keeps the nearest outline where several overlap
};

OutlineTexel PsOutline(Varyings i)
{
    float2 ab = i.ends.zw - i.ends.xy;
    float t = saturate(dot(i.p - i.ends.xy, ab) / max(dot(ab, ab), 1e-6));
    float d = distance(i.p, i.ends.xy + ab * t);

    OutlineTexel o;
    o.value = float4(d, lerp(i.path.x, i.path.y, t), i.path.z, 1.0);
    o.depth = saturate(d / range);
    return o;
}

float4 VsFill(float2 p : POSITION) : SV_Position
{
    return float4(p * toClip.xy + toClip.zw, 0.0, 1.0);
}

float4 PsFill(float4 position : SV_Position, bool front : SV_IsFrontFace) : SV_Target
{
    return float4(0.0, 0.0, front ? 1.0 : -1.0, 0.0);
}
