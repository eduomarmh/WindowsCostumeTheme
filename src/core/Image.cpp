#include "core/Image.h"

#include "core/Error.h"

#include <wincodec.h>

namespace costume {

std::vector<BYTE> DecodeImage(std::span<const std::byte> file, ImageSize size, AlphaMode alpha) {
    const auto& format =
        alpha == AlphaMode::Straight ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat32bppPBGRA;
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
    ThrowIfFailed(converter->Initialize(frame.Get(), format, WICBitmapDitherTypeNone, nullptr, 0,
                                        WICBitmapPaletteTypeCustom),
                  "WICConverterInitialize");
    ThrowIfFailed(factory->CreateBitmapScaler(&scaler), "WICScaler");
    ThrowIfFailed(scaler->Initialize(converter.Get(), size.width, size.height, WICBitmapInterpolationModeFant),
                  "WICScalerInitialize");

    const UINT stride = size.width * 4;
    std::vector<BYTE> pixels(static_cast<std::size_t>(stride) * size.height);
    ThrowIfFailed(scaler->CopyPixels(nullptr, stride, static_cast<UINT>(pixels.size()), pixels.data()),
                  "WICCopyPixels");
    return pixels;
}

}  // namespace costume
