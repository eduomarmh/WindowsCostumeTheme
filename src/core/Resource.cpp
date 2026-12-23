#include "core/Resource.h"

#include "core/Error.h"

namespace costume {

std::span<const std::byte> LoadEmbedded(int id) {
    const HMODULE module = GetModuleHandleW(nullptr);
    const HRSRC entry = FindResourceW(module, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    const HGLOBAL block = entry ? LoadResource(module, entry) : nullptr;
    const void* data = block ? LockResource(block) : nullptr;
    if (!data) {
        throw HResultError(HRESULT_FROM_WIN32(GetLastError()), "LoadEmbedded");
    }
    return {static_cast<const std::byte*>(data), SizeofResource(module, entry)};
}

}  // namespace costume
