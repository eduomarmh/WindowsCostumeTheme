#pragma once

#include <string>
#include <string_view>

namespace costume {

std::string ToUtf8(std::wstring_view text);
std::wstring FromUtf8(std::string_view text);

// Strips control characters and surrounding spaces, then limits the length without splitting a surrogate pair.
std::wstring SanitizeName(std::wstring_view text, std::size_t maxLength);

// True when the text contains Arabic letters, including their presentation forms.
bool ContainsArabic(std::wstring_view text) noexcept;

}  // namespace costume
