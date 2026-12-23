#pragma once

#include "core/Image.h"
#include "core/Win.h"

#include <d3d11_1.h>
#include <dxgi1_6.h>

#include <cstddef>
#include <span>

namespace costume {

class GraphicsDevice {
public:
    GraphicsDevice();

    ID3D11Device* Device() const noexcept { return device_.Get(); }
    ID3D11DeviceContext* Context() const noexcept { return context_.Get(); }

    ComPtr<IDXGISwapChain1> CreateSwapChain(HWND window, UINT width, UINT height) const;

    // Lets the driver release scratch memory while the wallpaper is standing still.
    void Trim() const;

private:
    ComPtr<IDXGIFactory2> factory_;
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
};

// Decodes an embedded image straight to the requested size, which keeps texture memory proportional to the screen.
ComPtr<ID3D11ShaderResourceView> CreateTextureFromImage(ID3D11Device* device, std::span<const std::byte> file,
                                                        ImageSize size);

ComPtr<ID3D11ShaderResourceView> CreateTextureFromPixels(ID3D11Device* device, std::span<const BYTE> pixels,
                                                         ImageSize size);

template <typename T>
ComPtr<ID3D11Buffer> CreateConstantBuffer(ID3D11Device* device) {
    static_assert(sizeof(T) % 16 == 0, "Constant buffers are sized in 16-byte registers");
    const CD3D11_BUFFER_DESC desc(sizeof(T), D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE);
    ComPtr<ID3D11Buffer> buffer;
    device->CreateBuffer(&desc, nullptr, &buffer);
    return buffer;
}

template <typename T>
void UpdateBuffer(ID3D11DeviceContext* context, ID3D11Buffer* buffer, const T& value) {
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        *static_cast<T*>(mapped.pData) = value;
        context->Unmap(buffer, 0);
    }
}

}  // namespace costume
