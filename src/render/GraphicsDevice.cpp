#include "render/GraphicsDevice.h"

#include "core/Error.h"

#include <wincodec.h>

#include <vector>

namespace costume {
namespace {

// Prefers the integrated GPU so the discrete one can stay asleep.
ComPtr<IDXGIAdapter1> SelectAdapter() {
    ComPtr<IDXGIFactory6> factory;
    ComPtr<IDXGIAdapter1> adapter;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        factory->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_MINIMUM_POWER, IID_PPV_ARGS(&adapter));
    }
    return adapter;
}

HRESULT CreateDevice(IDXGIAdapter1* adapter, D3D_DRIVER_TYPE type, ComPtr<ID3D11Device>& device,
                     ComPtr<ID3D11DeviceContext>& context) {
    constexpr D3D_FEATURE_LEVEL kLevels[] = {D3D_FEATURE_LEVEL_11_0};
    // A single internal driver thread is enough for this workload and saves memory.
    constexpr UINT kFlags = D3D11_CREATE_DEVICE_SINGLETHREADED | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS;
    return D3D11CreateDevice(adapter, type, nullptr, kFlags, kLevels, ARRAYSIZE(kLevels), D3D11_SDK_VERSION,
                             device.ReleaseAndGetAddressOf(), nullptr, context.ReleaseAndGetAddressOf());
}

}  // namespace

GraphicsDevice::GraphicsDevice() {
    const auto adapter = SelectAdapter();
    HRESULT result = E_FAIL;
    if (adapter) {
        result = CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, device_, context_);
    }
    if (FAILED(result)) {
        result = CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, device_, context_);
    }
    ThrowIfFailed(result, "D3D11CreateDevice");

    ComPtr<IDXGIDevice1> dxgiDevice;
    ComPtr<IDXGIAdapter> owner;
    ThrowIfFailed(device_.As(&dxgiDevice), "IDXGIDevice1");
    dxgiDevice->SetMaximumFrameLatency(1);
    ThrowIfFailed(dxgiDevice->GetAdapter(&owner), "GetAdapter");
    ThrowIfFailed(owner->GetParent(IID_PPV_ARGS(&factory_)), "IDXGIFactory2");
}

ComPtr<IDXGISwapChain1> GraphicsDevice::CreateSwapChain(HWND window, UINT width, UINT height) const {
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width;
    desc.Height = height;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    desc.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;

    ComPtr<IDXGISwapChain1> swapChain;
    if (FAILED(factory_->CreateSwapChainForHwnd(device_.Get(), window, &desc, nullptr, nullptr, &swapChain))) {
        desc.Flags = 0;
        ThrowIfFailed(factory_->CreateSwapChainForHwnd(device_.Get(), window, &desc, nullptr, nullptr, &swapChain),
                      "CreateSwapChainForHwnd");
    }
    factory_->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
    return swapChain;
}

void GraphicsDevice::Trim() const {
    ComPtr<IDXGIDevice3> dxgiDevice;
    if (SUCCEEDED(device_.As(&dxgiDevice))) {
        context_->ClearState();
        dxgiDevice->Trim();
    }
}

ComPtr<ID3D11ShaderResourceView> CreateTextureFromImage(ID3D11Device* device, std::span<const std::byte> file,
                                                        ImageSize size) {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    ComPtr<IWICBitmapScaler> scaler;

    ThrowIfFailed(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)),
                  "WICImagingFactory");
    ThrowIfFailed(factory->CreateStream(&stream), "WICStream");
    auto* bytes = reinterpret_cast<BYTE*>(const_cast<std::byte*>(file.data()));
    ThrowIfFailed(stream->InitializeFromMemory(bytes, static_cast<DWORD>(file.size())), "WICStreamMemory");
    ThrowIfFailed(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder),
                  "WICDecoder");
    ThrowIfFailed(decoder->GetFrame(0, &frame), "WICFrame");
    ThrowIfFailed(factory->CreateFormatConverter(&converter), "WICConverter");
    ThrowIfFailed(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                        WICBitmapPaletteTypeCustom),
                  "WICConverterInitialize");
    ThrowIfFailed(factory->CreateBitmapScaler(&scaler), "WICScaler");
    ThrowIfFailed(scaler->Initialize(converter.Get(), size.width, size.height, WICBitmapInterpolationModeFant),
                  "WICScalerInitialize");

    const UINT stride = size.width * 4;
    std::vector<BYTE> pixels(static_cast<std::size_t>(stride) * size.height);
    ThrowIfFailed(scaler->CopyPixels(nullptr, stride, static_cast<UINT>(pixels.size()), pixels.data()),
                  "WICCopyPixels");

    const CD3D11_TEXTURE2D_DESC desc(DXGI_FORMAT_B8G8R8A8_UNORM, size.width, size.height, 1, 1,
                                     D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_IMMUTABLE);
    const D3D11_SUBRESOURCE_DATA initial{pixels.data(), stride, 0};
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    ThrowIfFailed(device->CreateTexture2D(&desc, &initial, &texture), "CreateTexture2D");
    ThrowIfFailed(device->CreateShaderResourceView(texture.Get(), nullptr, &view), "CreateShaderResourceView");
    return view;
}

}  // namespace costume
