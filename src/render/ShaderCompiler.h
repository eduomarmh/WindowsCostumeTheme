#pragma once

#include "core/Win.h"

#include <d3d11.h>

#include <span>

namespace costume {

// Compiles the embedded HLSL at startup. The compiler library is unloaded together with this object.
class ShaderCompiler {
public:
    explicit ShaderCompiler(ID3D11Device* device);

    ComPtr<ID3D11VertexShader> Vertex(int resource, const char* entry,
                                      std::span<const D3D11_INPUT_ELEMENT_DESC> layout = {},
                                      ComPtr<ID3D11InputLayout>* inputLayout = nullptr) const;
    ComPtr<ID3D11PixelShader> Pixel(int resource, const char* entry) const;

private:
    ComPtr<ID3DBlob> Compile(int resource, const char* entry, const char* profile) const;

    UniqueLibrary library_;
    void* compile_ = nullptr;
    ID3D11Device* device_;
};

}  // namespace costume
