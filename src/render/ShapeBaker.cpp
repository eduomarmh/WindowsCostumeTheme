#include "render/ShapeBaker.h"

#include "core/Error.h"
#include "render/GraphicsDevice.h"
#include "resource.h"

#include <cstddef>

namespace costume {
namespace {

struct BakeConstants {
    float toClip[4];
    float range;
    float padding[3];
};

struct Segment {
    Point a, b;
    float from, to;
    float tag;
};

std::vector<Segment> BuildSegments(const VectorShape& shape) {
    std::vector<Segment> segments;
    float tag = 0;
    for (const auto& contour : shape.contours) {
        const auto& points = contour.points;
        const std::size_t count = points.size();
        if (count < 2) {
            continue;
        }
        const std::size_t first = segments.size();
        const std::size_t edges = contour.closed ? count : count - 1;
        float length = 0;
        for (std::size_t i = 0; i < edges; ++i) {
            const Point a = points[i];
            const Point b = points[(i + 1) % count];
            const float step = std::hypot(b.x - a.x, b.y - a.y);
            segments.push_back({a, b, length, length + step, shape.filled ? 0.0f : tag});
            length += step;
        }
        if (shape.units == PathUnits::Normalized && length > 0) {
            for (std::size_t i = first; i < segments.size(); ++i) {
                segments[i].from /= length;
                segments[i].to /= length;
            }
        }
        tag += 1;
    }
    return segments;
}

// Signed triangle fans: overlapping parts cancel out and leave the winding number of every texel.
std::vector<Point> BuildFans(const VectorShape& shape) {
    std::vector<Point> triangles;
    for (const auto& contour : shape.contours) {
        const auto& points = contour.points;
        for (std::size_t i = 1; i + 1 < points.size(); ++i) {
            triangles.insert(triangles.end(), {points[0], points[i], points[i + 1]});
        }
    }
    return triangles;
}

template <typename T>
ComPtr<ID3D11Buffer> CreateVertexBuffer(ID3D11Device* device, const std::vector<T>& vertices) {
    const CD3D11_BUFFER_DESC desc(static_cast<UINT>(vertices.size() * sizeof(T)), D3D11_BIND_VERTEX_BUFFER,
                                  D3D11_USAGE_IMMUTABLE);
    const D3D11_SUBRESOURCE_DATA initial{vertices.data(), 0, 0};
    ComPtr<ID3D11Buffer> buffer;
    ThrowIfFailed(device->CreateBuffer(&desc, &initial, &buffer), "CreateVertexBuffer");
    return buffer;
}

}  // namespace

ShapeBaker::ShapeBaker(ID3D11Device* device, const ShaderCompiler& compiler) {
    constexpr auto kInstance = D3D11_INPUT_PER_INSTANCE_DATA;
    const D3D11_INPUT_ELEMENT_DESC outline[] = {
        {"A", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Segment, a), kInstance, 1},
        {"B", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Segment, b), kInstance, 1},
        {"ALONG", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Segment, from), kInstance, 1},
        {"TAG", 0, DXGI_FORMAT_R32_FLOAT, 0, offsetof(Segment, tag), kInstance, 1},
    };
    const D3D11_INPUT_ELEMENT_DESC fill[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    outlineVertex_ = compiler.Vertex(IDR_SHADER_BAKE, "VsOutline", outline, &outlineLayout_);
    outlinePixel_ = compiler.Pixel(IDR_SHADER_BAKE, "PsOutline");
    fillVertex_ = compiler.Vertex(IDR_SHADER_BAKE, "VsFill", fill, &fillLayout_);
    fillPixel_ = compiler.Pixel(IDR_SHADER_BAKE, "PsFill");

    CD3D11_BLEND_DESC blend(D3D11_DEFAULT);
    ThrowIfFailed(device->CreateBlendState(&blend, &writeOutline_), "CreateBlendState");
    auto& target = blend.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.SrcBlend = target.DestBlend = D3D11_BLEND_ONE;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_BLUE;
    ThrowIfFailed(device->CreateBlendState(&blend, &addWinding_), "CreateBlendState");

    CD3D11_DEPTH_STENCIL_DESC depth(D3D11_DEFAULT);
    ThrowIfFailed(device->CreateDepthStencilState(&depth, &nearest_), "CreateDepthStencilState");
    depth.DepthEnable = FALSE;
    ThrowIfFailed(device->CreateDepthStencilState(&depth, &noDepth_), "CreateDepthStencilState");

    CD3D11_RASTERIZER_DESC raster(D3D11_DEFAULT);
    raster.CullMode = D3D11_CULL_NONE;
    ThrowIfFailed(device->CreateRasterizerState(&raster, &twoSided_), "CreateRasterizerState");

    constants_ = CreateConstantBuffer<BakeConstants>(device);
}

BakedShape ShapeBaker::Bake(ID3D11DeviceContext* context, const VectorShape& shape, float range,
                            float resolution) const {
    const auto segments = BuildSegments(shape);
    if (segments.empty()) {
        return {};
    }

    ComPtr<ID3D11Device> device;
    context->GetDevice(&device);

    BakedShape baked;
    baked.rect = shape.Bounds().Inflated(range);
    baked.range = range;

    const auto texels = [resolution](float units) {
        return static_cast<UINT>(std::clamp(std::ceil(units * resolution), 1.0f, 4096.0f));
    };
    const UINT width = texels(baked.rect.width);
    const UINT height = texels(baked.rect.height);

    ComPtr<ID3D11Texture2D> color, depth;
    ComPtr<ID3D11RenderTargetView> colorView;
    ComPtr<ID3D11DepthStencilView> depthView;
    const CD3D11_TEXTURE2D_DESC colorDesc(DXGI_FORMAT_R16G16B16A16_FLOAT, width, height, 1, 1,
                                          D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
    const CD3D11_TEXTURE2D_DESC depthDesc(DXGI_FORMAT_D32_FLOAT, width, height, 1, 1, D3D11_BIND_DEPTH_STENCIL);
    ThrowIfFailed(device->CreateTexture2D(&colorDesc, nullptr, &color), "CreateBakeTarget");
    ThrowIfFailed(device->CreateTexture2D(&depthDesc, nullptr, &depth), "CreateBakeDepth");
    ThrowIfFailed(device->CreateRenderTargetView(color.Get(), nullptr, &colorView), "CreateBakeTargetView");
    ThrowIfFailed(device->CreateDepthStencilView(depth.Get(), nullptr, &depthView), "CreateBakeDepthView");
    ThrowIfFailed(device->CreateShaderResourceView(color.Get(), nullptr, &baked.texture), "CreateBakeResource");

    const float sx = 2.0f / baked.rect.width;
    const float sy = -2.0f / baked.rect.height;
    UpdateBuffer(context, constants_.Get(),
                 BakeConstants{{sx, sy, -1.0f - baked.rect.left * sx, 1.0f - baked.rect.top * sy}, range, {}});

    const float farAway[] = {range, 0, 0, 0};
    context->ClearRenderTargetView(colorView.Get(), farAway);
    context->ClearDepthStencilView(depthView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);

    const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetState(twoSided_.Get());
    context->OMSetRenderTargets(1, colorView.GetAddressOf(), depthView.Get());
    context->VSSetConstantBuffers(0, 1, constants_.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, constants_.GetAddressOf());

    const auto outlineBuffer = CreateVertexBuffer(device.Get(), segments);
    UINT stride = sizeof(Segment);
    const UINT offset = 0;
    context->IASetInputLayout(outlineLayout_.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    context->IASetVertexBuffers(0, 1, outlineBuffer.GetAddressOf(), &stride, &offset);
    context->VSSetShader(outlineVertex_.Get(), nullptr, 0);
    context->PSSetShader(outlinePixel_.Get(), nullptr, 0);
    context->OMSetBlendState(writeOutline_.Get(), nullptr, 0xFFFFFFFF);
    context->OMSetDepthStencilState(nearest_.Get(), 0);
    context->DrawInstanced(4, static_cast<UINT>(segments.size()), 0, 0);

    if (const auto fans = shape.filled ? BuildFans(shape) : std::vector<Point>{}; !fans.empty()) {
        const auto fillBuffer = CreateVertexBuffer(device.Get(), fans);
        stride = sizeof(Point);
        context->IASetInputLayout(fillLayout_.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->IASetVertexBuffers(0, 1, fillBuffer.GetAddressOf(), &stride, &offset);
        context->VSSetShader(fillVertex_.Get(), nullptr, 0);
        context->PSSetShader(fillPixel_.Get(), nullptr, 0);
        context->OMSetBlendState(addWinding_.Get(), nullptr, 0xFFFFFFFF);
        context->OMSetDepthStencilState(noDepth_.Get(), 0);
        context->Draw(static_cast<UINT>(fans.size()), 0);
    }

    // Leaves no reference to the temporary targets, so they are freed right away.
    context->ClearState();
    return baked;
}

}  // namespace costume
