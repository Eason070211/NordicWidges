#pragma once
// Utf.h - UTF-8 <-> UTF-16 conversion helpers.

#include <string>
#include <string_view>

namespace nw::utf {

std::wstring FromUtf8(std::string_view text);
std::string ToUtf8(std::wstring_view text);

}  // namespace nw::utf
