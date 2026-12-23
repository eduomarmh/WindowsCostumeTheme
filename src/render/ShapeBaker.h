#pragma once

#include "core/Win.h"
#include "render/Geometry.h"
#include "render/ShaderCompiler.h"

#include <d3d11.h>

namespace costume {

// A vector shape stored as a distance field. Glow, reveal and highlights are then a single texture lookup.
struct BakedShape {
    ComPtr<ID3D11ShaderResourceView> texture;
    Box rect;         // Area covered by the texture, in artwork units.
    float range = 1;  // Largest distance recorded around the outline.

    explicit operator bool() const noexcept { return texture != nullptr; }
};

class ShapeBaker {
public:
    ShapeBaker(ID3D11Device* device, const ShaderCompiler& compiler);

    // resolution is measured in texels per artwork unit.
    BakedShape Bake(ID3D11DeviceContext* context, const VectorShape& shape, float range, float resolution) const;

private:
    ComPtr<ID3D11VertexShader> outlineVertex_, fillVertex_;
    ComPtr<ID3D11PixelShader> outlinePixel_, fillPixel_;
    ComPtr<ID3D11InputLayout> outlineLayout_, fillLayout_;
    ComPtr<ID3D11BlendState> writeOutline_, addWinding_;
    ComPtr<ID3D11DepthStencilState> nearest_, noDepth_;
    ComPtr<ID3D11RasterizerState> twoSided_;
    ComPtr<ID3D11Buffer> constants_;
};

}  // namespace costume
