#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace dh
{
namespace path_detail
{
inline size_t utf8_width(unsigned char lead)
{
    if (lead >= 0xc2 && lead <= 0xdf)
    {
        return 2;
    }

    if (lead >= 0xe0 && lead <= 0xef)
    {
        return 3;
    }

    if (lead >= 0xf0 && lead <= 0xf4)
    {
        return 4;
    }

    return 0;
}

inline bool invalid_utf8_prefix(unsigned char lead, unsigned char second)
{
    // Reject overlong encodings, surrogate code points and values above U+10FFFF.
    return (lead == 0xe0 && second < 0xa0) || (lead == 0xed && second >= 0xa0) ||
           (lead == 0xf0 && second < 0x90) || (lead == 0xf4 && second >= 0x90);
}
} // namespace path_detail

inline std::optional<size_t> invalid_utf8(std::string_view text)
{
    constexpr unsigned char continuation_mask = 0xc0;
    constexpr unsigned char continuation_prefix = 0x80;
    for (size_t start = 0; start < text.size();)
    {
        const auto lead = static_cast<unsigned char>(text[start]);
        if (lead < 0x80)
        {
            ++start;
            continue;
        }

        const auto length = path_detail::utf8_width(lead);
        if (!length || length > text.size() - start ||
            path_detail::invalid_utf8_prefix(lead, static_cast<unsigned char>(text[start + 1])))
        {
            return start;
        }

        for (size_t index = 1; index < length; ++index)
        {
            if ((static_cast<unsigned char>(text[start + index]) & continuation_mask) != continuation_prefix)
            {
                return start;
            }
        }

        start += length;
    }

    return std::nullopt;
}

inline std::filesystem::path from_utf8(std::string_view text)
{
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

inline std::string path_utf8(const std::filesystem::path &path)
{
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}
} // namespace dh
