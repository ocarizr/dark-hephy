#pragma once
#include <charconv>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <optional>
#include <result/result.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dh::json
{
using Fields = std::map<std::string_view, std::string_view, std::less<>>;

namespace detail
{
using namespace std::string_view_literals;
constexpr auto whitespace = " \t\r\n"sv;
constexpr auto digits = "0123456789"sv;

// Field views refer to the input. Nested values can be read separately.
class JsonReader
{
    std::string_view text_;
    size_t offset_ = 0;
    static constexpr auto max_depth = 64u;

    static Error invalid()
    {
        return {ErrorCode::InvalidInput, "Invalid or unsupported Unreal JSON metadata"};
    }

    char peek()
    {
        while (offset_ < text_.size() && whitespace.find(text_[offset_]) != whitespace.npos)
        {
            ++offset_;
        }

        return offset_ < text_.size() ? text_[offset_] : '\0';
    }

    bool take(char c)
    {
        if (peek() != c)
        {
            return false;
        }

        ++offset_;
        return true;
    }

    Result<std::string_view> string()
    {
        if (!take('"'))
        {
            return Result<std::string_view>::failure(invalid());
        }

        const auto start = offset_;
        while (offset_ < text_.size())
        {
            const auto c = text_[offset_++];
            if (c == '"')
            {
                return Result<std::string_view>::success(text_.substr(start, offset_ - start - 1));
            }

            if (static_cast<unsigned char>(c) < ' ')
            {
                return Result<std::string_view>::failure(invalid());
            }

            if (c == '\\')
            {
                constexpr auto escapes = "\"\\/bfnrtu"sv;
                if (offset_ == text_.size() || escapes.find(text_[offset_]) == escapes.npos)
                {
                    return Result<std::string_view>::failure(invalid());
                }

                if (text_[offset_++] == 'u')
                {
                    constexpr auto hex = "0123456789abcdefABCDEF"sv;
                    constexpr auto hex_width = 4u;
                    const auto code = text_.substr(offset_, hex_width);
                    if (code.size() != hex_width || code.find_first_not_of(hex) != code.npos)
                    {
                        return Result<std::string_view>::failure(invalid());
                    }

                    offset_ += hex_width;
                }
            }
        }

        return Result<std::string_view>::failure(invalid());
    }

    bool take_digits()
    {
        const auto start = offset_;
        while (offset_ < text_.size() && digits.find(text_[offset_]) != digits.npos)
        {
            ++offset_;
        }

        return offset_ != start;
    }

    Result<void> number()
    {
        if (text_[offset_] == '-')
        {
            ++offset_;
        }

        if (offset_ < text_.size() && text_[offset_] == '0')
        {
            ++offset_;
        }
        else if (!take_digits())
        {
            return Result<void>::failure(invalid());
        }

        if (offset_ < text_.size() && text_[offset_] == '.')
        {
            ++offset_;
            if (!take_digits())
            {
                return Result<void>::failure(invalid());
            }
        }

        if (offset_ < text_.size() && (text_[offset_] == 'e' || text_[offset_] == 'E'))
        {
            ++offset_;
            if (offset_ < text_.size() && (text_[offset_] == '+' || text_[offset_] == '-'))
            {
                ++offset_;
            }

            if (!take_digits())
            {
                return Result<void>::failure(invalid());
            }
        }

        return Result<void>::success();
    }

    Result<void> array(unsigned depth)
    {
        if (take(']'))
        {
            return Result<void>::success();
        }

        do
        {
            auto item = value(depth);
            if (!item)
            {
                return item;
            }
        } while (take(','));

        return take(']') ? Result<void>::success() : Result<void>::failure(invalid());
    }

    Result<void> value(unsigned depth)
    {
        if (depth >= max_depth)
        {
            return Result<void>::failure(invalid());
        }

        const auto c = peek();
        switch (c)
        {
        case '{':
            return object(depth + 1);
        case '[':
            ++offset_;
            return array(depth + 1);
        case '"': {
            auto parsed = string();
            if (auto *error = parsed.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            return Result<void>::success();
        }
        default:
            break;
        }

        if (c == '-' || digits.find(c) != digits.npos)
        {
            return number();
        }

        for (const auto literal : {"true"sv, "false"sv, "null"sv})
        {
            if (text_.substr(offset_).starts_with(literal))
            {
                offset_ += literal.size();
                return Result<void>::success();
            }
        }

        return Result<void>::failure(invalid());
    }

    Result<void> member(unsigned depth, Fields *fields)
    {
        auto key_result = string();
        if (auto *error = key_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (!take(':'))
        {
            return Result<void>::failure(invalid());
        }

        peek();
        const auto start = offset_;
        auto parsed = value(depth);
        if (!parsed)
        {
            return parsed;
        }

        const auto key = *key_result.value_if();
        if (fields && (key.find('\\') != key.npos ||
                       !fields->emplace(key, text_.substr(start, offset_ - start)).second))
        {
            return Result<void>::failure(invalid());
        }

        return Result<void>::success();
    }

    Result<void> object(unsigned depth, Fields *fields = nullptr)
    {
        if (!take('{'))
        {
            return Result<void>::failure(invalid());
        }

        if (take('}'))
        {
            return Result<void>::success();
        }

        do
        {
            auto parsed = member(depth, fields);
            if (!parsed)
            {
                return parsed;
            }
        } while (take(','));

        return take('}') ? Result<void>::success() : Result<void>::failure(invalid());
    }

  public:
    explicit JsonReader(std::string_view text) : text_(text)
    {
    }

    Result<Fields> fields()
    {
        Fields result;
        auto parsed = object(0, &result);
        if (auto *error = parsed.error_if())
        {
            return Result<Fields>::failure(std::move(*error));
        }

        peek();
        if (offset_ != text_.size())
        {
            return Result<Fields>::failure(invalid());
        }

        return Result<Fields>::success(std::move(result));
    }

    Result<std::vector<Fields>> objects()
    {
        if (!take('['))
        {
            return Result<std::vector<Fields>>::failure(invalid());
        }

        std::vector<Fields> result;
        if (!take(']'))
        {
            do
            {
                auto parsed = object(0, &result.emplace_back());
                if (auto *error = parsed.error_if())
                {
                    return Result<std::vector<Fields>>::failure(std::move(*error));
                }
            } while (take(','));

            if (!take(']'))
            {
                return Result<std::vector<Fields>>::failure(invalid());
            }
        }

        peek();
        if (offset_ != text_.size())
        {
            return Result<std::vector<Fields>>::failure(invalid());
        }

        return Result<std::vector<Fields>>::success(std::move(result));
    }
};

} // namespace detail

inline Result<Fields> json_fields(std::string_view text)
{
    return detail::JsonReader(text).fields();
}

inline Result<std::vector<Fields>> json_objects(std::string_view text)
{
    return detail::JsonReader(text).objects();
}

inline std::optional<std::string_view> string_field(const Fields &fields, std::string_view key)
{
    const auto field = fields.find(key);
    if (field != fields.end() && field->second.starts_with('"'))
    {
        const auto value = field->second.substr(1, field->second.size() - 2);
        if (value.find('\\') == value.npos)
        {
            return value;
        }
    }

    return std::nullopt;
}

inline Result<std::uint64_t> unsigned_field(const Fields &fields, std::string_view key,
                                            const char *diagnostic)
{
    const auto field = fields.find(key);
    if (field == fields.end())
    {
        return Result<std::uint64_t>::failure({ErrorCode::NotFound, diagnostic});
    }

    const auto value = field->second;
    if (value.empty())
    {
        return Result<std::uint64_t>::failure({ErrorCode::InvalidInput, diagnostic});
    }

    std::uint64_t result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (end != value.data() + value.size() || error != std::errc{})
    {
        return Result<std::uint64_t>::failure({ErrorCode::InvalidInput, diagnostic});
    }

    return Result<std::uint64_t>::success(result);
}

inline Result<std::string_view> require_string_field(const Fields &fields, std::string_view key,
                                                     std::string_view diagnostic)
{
    const auto value = string_field(fields, key);
    if (!value || value->empty())
    {
        return Result<std::string_view>::failure(
            {ErrorCode::InvalidInput, std::string(diagnostic) + std::string(key)});
    }

    return Result<std::string_view>::success(*value);
}

inline Result<bool> match_string_fields(
    const Fields &fields, std::initializer_list<std::pair<std::string_view, std::string_view>> expected,
    std::string_view diagnostic)
{
    for (const auto &[key, expected_value] : expected)
    {
        auto value = require_string_field(fields, key, diagnostic);
        if (auto *error = value.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        if (*value.value_if() != expected_value)
        {
            return Result<bool>::success(false);
        }
    }

    return Result<bool>::success(true);
}

} // namespace dh::json
