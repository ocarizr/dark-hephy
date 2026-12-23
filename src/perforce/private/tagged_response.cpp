#include "tagged_response.hpp"
#include <algorithm>
#include <models/json_fields.hpp>

namespace dh::source_control::detail
{
namespace
{
Result<char> decode_escape(char character, bool description)
{
    if (description)
    {
        switch (character)
        {
        case 'n':
            return Result<char>::success('\n');
        case 'r':
            return Result<char>::success('\r');
        case 't':
            return Result<char>::success('\t');
        }
    }

    if (character == '\\' || character == '"' || character == '/')
    {
        return Result<char>::success(character);
    }

    return Result<char>::failure({ErrorCode::InvalidInput, "Unsupported escaped Perforce evidence"});
}

Result<std::string> decode(std::string_view raw, bool description)
{
    if (!raw.starts_with('"'))
    {
        return Result<std::string>::success(raw);
    }

    if (raw.size() < 2 || !raw.ends_with('"'))
    {
        return Result<std::string>::failure({ErrorCode::InvalidInput, "Incomplete quoted Perforce evidence"});
    }

    raw.remove_prefix(1);
    raw.remove_suffix(1);
    std::string value;
    for (size_t index = 0; index < raw.size(); ++index)
    {
        auto character = raw[index];
        if (character == '\\')
        {
            if (++index == raw.size())
            {
                return Result<std::string>::failure(
                    {ErrorCode::InvalidInput, "Incomplete escaped Perforce evidence"});
            }

            auto escape = decode_escape(raw[index], description);
            if (auto *error = escape.error_if())
            {
                return Result<std::string>::failure(std::move(*error));
            }

            character = *escape.value_if();
        }

        value += character;
    }

    return Result<std::string>::success(std::move(value));
}

bool requested_field(std::span<const std::string_view> keys, std::string_view key)
{
    return std::ranges::find(keys, key) != keys.end() ||
           (key.starts_with("View") && std::ranges::find(keys, "View0") != keys.end()) ||
           (key.starts_with("LimitView") && std::ranges::find(keys, "LimitView0") != keys.end());
}

} // namespace

Result<Rows> parse_response(std::string_view text, std::span<const std::string_view> keys,
                            bool allow_no_matches)
{
    Rows result;
    while (!text.empty())
    {
        const auto end = text.find('\n');
        if (end == text.npos)
        {
            return Result<Rows>::failure({ErrorCode::InvalidInput, "Incomplete Perforce command response"});
        }

        auto parsed = json::json_fields(text.substr(0, end));
        const auto *row_result = parsed.value_if();
        if (!row_result)
        {
            return Result<Rows>::failure(
                {ErrorCode::InvalidInput, "Malformed tagged Perforce read response"});
        }

        const auto &row = *row_result;

        text.remove_prefix(end + 1);
        if (const auto severity = row.find("severity"); severity != row.end())
        {
            const auto generic = row.find("generic");
            if (allow_no_matches && severity->second == "2" && generic != row.end() &&
                generic->second == "17")
            {
                continue;
            }

            return Result<Rows>::failure(
                {ErrorCode::DependencyFailure, "Perforce rejected the read or returned a warning"});
        }

        Row selected;
        for (const auto &[key, value] : row)
        {
            if (requested_field(keys, key))
            {
                auto decoded = decode(value, key == "desc" || key == "Description");
                if (auto *error = decoded.error_if())
                {
                    return Result<Rows>::failure(std::move(*error));
                }

                selected.emplace(key, std::move(*decoded.value_if()));
            }
        }

        if (selected.empty())
        {
            return Result<Rows>::failure(
                {ErrorCode::InvalidInput, "Perforce returned an unexpected read record"});
        }

        result.push_back(std::move(selected));
    }

    return Result<Rows>::success(std::move(result));
}
} // namespace dh::source_control::detail
