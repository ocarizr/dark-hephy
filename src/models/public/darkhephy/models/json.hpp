#pragma once

#include <string>
#include <string_view>

namespace dh
{
inline std::string json_string(std::string_view value)
{
    constexpr std::string_view lower_hex = "0123456789abcdef";
    std::string result = "\"";
    for (const unsigned char c : value)
    {
        if (c == '"' || c == '\\')
        {
            result += '\\';
            result += static_cast<char>(c);
        }
        else if (c < 32)
        {
            result += "\\u00";
            result += lower_hex[c >> 4];
            result += lower_hex[c & 15];
        }
        else
        {
            result += static_cast<char>(c);
        }
    }

    return result + '"';
}
} // namespace dh
