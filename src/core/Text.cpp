#include "core/Text.h"

#include "core/Win.h"

#include <algorithm>

namespace costume {

std::string ToUtf8(std::wstring_view text) {
    if (text.empty()) {
        return {};
    }
    const int length = static_cast<int>(text.size());
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), length, nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), length, result.data(), size, nullptr, nullptr);
    return result;
}

std::wstring FromUtf8(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int length = static_cast<int>(text.size());
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), length, nullptr, 0);
    std::wstring result(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), length, result.data(), size);
    return result;
}

std::wstring SanitizeName(std::wstring_view text, std::size_t maxLength) {
    std::wstring result;
    result.reserve(text.size());
    for (const wchar_t c : text) {
        if (c >= 0x20 && c != 0x7F) {
            result.push_back(c);
        }
    }

    const auto first = result.find_first_not_of(L' ');
    if (first == std::wstring::npos) {
        return {};
    }
    result.erase(0, first);

    if (result.size() > maxLength) {
        const bool splitsPair = IS_HIGH_SURROGATE(result[maxLength - 1]);
        result.resize(splitsPair ? maxLength - 1 : maxLength);
    }
    result.erase(result.find_last_not_of(L' ') + 1);
    return result;
}

bool ContainsArabic(std::wstring_view text) noexcept {
    return std::any_of(text.begin(), text.end(), [](wchar_t c) {
        return (c >= 0x0600 && c <= 0x08FF) || (c >= 0xFB50 && c <= 0xFEFC);
    });
}

}  // namespace costume
