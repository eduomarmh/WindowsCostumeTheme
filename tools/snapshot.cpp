// Renders single frames without a window. Used to review artwork changes and as a rendering smoke test.
//   snapshot <output-prefix> <width> <height> <settings.ini | -> <seconds>...

#include "core/Error.h"
#include "render/SceneRenderer.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

using namespace costume;

namespace {

void WriteBitmap(const std::string& path, const std::vector<std::uint8_t>& pixels, UINT width, UINT height) {
    BITMAPFILEHEADER file{};
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = static_cast<LONG>(width);
    info.biHeight = -static_cast<LONG>(height);
    info.biPlanes = 1;
    info.biBitCount = 32;
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + static_cast<DWORD>(pixels.size());

    std::ofstream stream(path, std::ios::binary);
    stream.write(reinterpret_cast<const char*>(&file), sizeof(file));
    stream.write(reinterpret_cast<const char*>(&info), sizeof(info));
    stream.write(reinterpret_cast<const char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
}

std::vector<std::uint8_t> ReadBack(const GraphicsDevice& graphics, ID3D11Texture2D* texture, UINT width, UINT height) {
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    ThrowIfFailed(graphics.Device()->CreateTexture2D(&desc, nullptr, &staging), "CreateStaging");
    graphics.Context()->CopyResource(staging.Get(), texture);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    ThrowIfFailed(graphics.Context()->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "MapStaging");
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4);
    for (UINT y = 0; y < height; ++y) {
        const auto* row = static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch;
        std::copy_n(row, width * 4, pixels.data() + static_cast<std::size_t>(y) * width * 4);
    }
    graphics.Context()->Unmap(staging.Get(), 0);
    return pixels;
}

void Run(int argc, char** argv) {
    const std::string prefix = argv[1];
    const auto width = static_cast<UINT>(std::atoi(argv[2]));
    const auto height = static_cast<UINT>(std::atoi(argv[3]));
    const std::string settingsFile = argv[4];
    const auto settings = settingsFile == "-" ? Settings{} : SettingsStore(settingsFile).Load();

    const GraphicsDevice graphics;
    // 48 of 864 units, the share of a default taskbar on a common laptop display.
    SceneRenderer scene(graphics, width, height, height / 18, settings);
    SYSTEMTIME now{2026, 12, 3, 23, 14, 17, 30, 0};
    scene.UpdateClock(now);

    const CD3D11_TEXTURE2D_DESC desc(DXGI_FORMAT_B8G8R8A8_UNORM, width, height, 1, 1, D3D11_BIND_RENDER_TARGET);
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11RenderTargetView> view;
    ThrowIfFailed(graphics.Device()->CreateTexture2D(&desc, nullptr, &texture), "CreateTarget");
    ThrowIfFailed(graphics.Device()->CreateRenderTargetView(texture.Get(), nullptr, &view), "CreateTargetView");

    const float unit = static_cast<float>(height) / 1080.0f;
    scene.SetWindowSnow({{300 * unit, 1000 * unit, 420 * unit, 1.0f, 12.0f}});

    float time = 0;
    for (int i = 5; i < argc; ++i) {
        const float target = std::strtof(argv[i], nullptr);
        // The scene clamps long steps, so time advances through frames that are never read back.
        while (time < target - 0.0005f) {
            const float step = std::min(target - time, 0.1f);
            scene.Render(view.Get(), {step, {}, false, step});
            time += step;
        }
        scene.Render(view.Get(), {});
        const auto pixels = ReadBack(graphics, texture.Get(), width, height);
        for (std::size_t alpha = 3; alpha < pixels.size(); alpha += 4) {
            if (pixels[alpha] != 0xFF) {
                throw HResultError(E_FAIL, "The frame is not opaque");
            }
        }
        WriteBitmap(prefix + std::to_string(i - 5) + ".bmp", pixels, width, height);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 6) {
        std::puts("usage: snapshot <output-prefix> <width> <height> <settings.ini | -> <seconds>...");
        return 2;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        return 1;
    }
    int result = 0;
    try {
        Run(argc, argv);
    } catch (const HResultError& error) {
        std::printf("%s (0x%08lX)\n", error.what(), static_cast<unsigned long>(error.Code()));
        result = 1;
    }
    CoUninitialize();
    return result;
}
