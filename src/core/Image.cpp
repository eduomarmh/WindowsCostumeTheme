#include "core/Image.h"

#include "core/Error.h"

#include <wincodec.h>

#include <algorithm>

namespace costume {

namespace {

struct DecodedFrame {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapFrameDecode> frame;
};

DecodedFrame OpenFrame(std::span<const std::byte> file) {
    DecodedFrame decoded;
    ComPtr<IWICBitmapDecoder> decoder;
    ThrowIfFailed(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&decoded.factory)),
                  "WICImagingFactory");
    ThrowIfFailed(decoded.factory->CreateStream(&decoded.stream), "WICStream");
    auto* bytes = reinterpret_cast<BYTE*>(const_cast<std::byte*>(file.data()));
    ThrowIfFailed(decoded.stream->InitializeFromMemory(bytes, static_cast<DWORD>(file.size())), "WICStreamMemory");
    ThrowIfFailed(decoded.factory->CreateDecoderFromStream(decoded.stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand,
                                                           &decoder),
                  "WICDecoder");
    ThrowIfFailed(decoder->GetFrame(0, &decoded.frame), "WICFrame");
    return decoded;
}

std::vector<BYTE> ConvertAndScale(IWICImagingFactory* factory, IWICBitmapSource* source, ImageSize size,
                                  const WICPixelFormatGUID& format) {
    ComPtr<IWICFormatConverter> converter;
    ComPtr<IWICBitmapScaler> scaler;
    ThrowIfFailed(factory->CreateFormatConverter(&converter), "WICConverter");
    ThrowIfFailed(converter->Initialize(source, format, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom),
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

}  // namespace

std::vector<BYTE> DecodeImage(std::span<const std::byte> file, ImageSize size, AlphaMode alpha) {
    const auto decoded = OpenFrame(file);
    return ConvertAndScale(decoded.factory.Get(), decoded.frame.Get(), size,
                           alpha == AlphaMode::Straight ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat32bppPBGRA);
}

std::vector<BYTE> DecodeSquareImage(std::span<const std::byte> file, UINT side) {
    const auto decoded = OpenFrame(file);
    UINT width = 0;
    UINT height = 0;
    ComPtr<IWICBitmapClipper> clipper;
    ThrowIfFailed(decoded.frame->GetSize(&width, &height), "WICSize");
    ThrowIfFailed(decoded.factory->CreateBitmapClipper(&clipper), "WICClipper");
    const auto edge = static_cast<INT>(std::min(width, height));
    const WICRect middle{(static_cast<INT>(width) - edge) / 2, (static_cast<INT>(height) - edge) / 2, edge, edge};
    ThrowIfFailed(clipper->Initialize(decoded.frame.Get(), &middle), "WICClipperInitialize");
    return ConvertAndScale(decoded.factory.Get(), clipper.Get(), {side, side}, GUID_WICPixelFormat32bppPBGRA);
}

}  // namespace costume
