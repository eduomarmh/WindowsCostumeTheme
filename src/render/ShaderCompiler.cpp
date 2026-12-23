#include "render/ShaderCompiler.h"

#include "core/Error.h"
#include "core/Resource.h"
#include "resource.h"

#include <d3dcompiler.h>

#include <cstring>
#include <string>

namespace costume {
namespace {

class EmbeddedInclude final : public ID3DInclude {
public:
    HRESULT STDMETHODCALLTYPE Open(D3D_INCLUDE_TYPE, LPCSTR name, LPCVOID, LPCVOID* data, UINT* size) override {
        if (std::strcmp(name, "common.hlsli") != 0) {
            return E_INVALIDARG;
        }
        const auto source = LoadEmbedded(IDR_SHADER_COMMON);
        *data = source.data();
        *size = static_cast<UINT>(source.size());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Close(LPCVOID) override { return S_OK; }
};

}  // namespace

ShaderCompiler::ShaderCompiler(ID3D11Device* device)
    : library_(LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)), device_(device) {
    if (library_) {
        compile_ = reinterpret_cast<void*>(GetProcAddress(library_.get(), "D3DCompile"));
    }
    if (!compile_) {
        throw HResultError(HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND), "d3dcompiler_47.dll");
    }
}

ComPtr<ID3DBlob> ShaderCompiler::Compile(int resource, const char* entry, const char* profile) const {
    const auto source = LoadEmbedded(resource);
    EmbeddedInclude include;
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> errors;
    const HRESULT result = reinterpret_cast<pD3DCompile>(compile_)(
        source.data(), source.size(), entry, nullptr, &include, entry, profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
        &code, &errors);
    if (FAILED(result)) {
        std::string message = std::string("Shader ") + entry;
        if (errors) {
            message.append(": ").append(static_cast<const char*>(errors->GetBufferPointer()));
        }
        throw HResultError(result, message.c_str());
    }
    return code;
}

ComPtr<ID3D11VertexShader> ShaderCompiler::Vertex(int resource, const char* entry,
                                                  std::span<const D3D11_INPUT_ELEMENT_DESC> layout,
                                                  ComPtr<ID3D11InputLayout>* inputLayout) const {
    const auto code = Compile(resource, entry, "vs_5_0");
    ComPtr<ID3D11VertexShader> shader;
    ThrowIfFailed(device_->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &shader),
                  "CreateVertexShader");
    if (inputLayout) {
        ThrowIfFailed(device_->CreateInputLayout(layout.data(), static_cast<UINT>(layout.size()),
                                                 code->GetBufferPointer(), code->GetBufferSize(),
                                                 inputLayout->ReleaseAndGetAddressOf()),
                      "CreateInputLayout");
    }
    return shader;
}

ComPtr<ID3D11PixelShader> ShaderCompiler::Pixel(int resource, const char* entry) const {
    const auto code = Compile(resource, entry, "ps_5_0");
    ComPtr<ID3D11PixelShader> shader;
    ThrowIfFailed(device_->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &shader),
                  "CreatePixelShader");
    return shader;
}

}  // namespace costume
