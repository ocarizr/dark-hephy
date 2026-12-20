#pragma once
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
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

    [[noreturn]] static void invalid()
    {
        throw std::runtime_error("Invalid or unsupported Unreal JSON metadata");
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

    void expect(char c)
    {
        if (!take(c))
        {
            invalid();
        }
    }

    std::string_view string()
    {
        expect('"');
        const auto start = offset_;
        while (offset_ < text_.size())
        {
            const auto c = text_[offset_++];
            if (c == '"')
            {
                return text_.substr(start, offset_ - start - 1);
            }

            if (static_cast<unsigned char>(c) < ' ')
            {
                invalid();
            }

            if (c == '\\')
            {
                constexpr auto escapes = "\"\\/bfnrtu"sv;
                if (offset_ == text_.size() || escapes.find(text_[offset_]) == escapes.npos)
                {
                    invalid();
                }

                if (text_[offset_++] == 'u')
                {
                    constexpr auto hex = "0123456789abcdefABCDEF"sv;
                    constexpr auto hex_width = 4u;
                    const auto code = text_.substr(offset_, hex_width);
                    if (code.size() != hex_width || code.find_first_not_of(hex) != code.npos)
                    {
                        invalid();
                    }

                    offset_ += hex_width;
                }
            }
        }

        invalid();
    }

    void digit_run()
    {
        const auto start = offset_;
        while (offset_ < text_.size() && digits.find(text_[offset_]) != digits.npos)
        {
            ++offset_;
        }

        if (offset_ == start)
        {
            invalid();
        }
    }

    void number()
    {
        if (text_[offset_] == '-')
        {
            ++offset_;
        }

        if (offset_ < text_.size() && text_[offset_] == '0')
        {
            ++offset_;
        }
        else
        {
            digit_run();
        }

        if (offset_ < text_.size() && text_[offset_] == '.')
        {
            ++offset_;
            digit_run();
        }

        if (offset_ < text_.size() && (text_[offset_] == 'e' || text_[offset_] == 'E'))
        {
            ++offset_;
            if (offset_ < text_.size() && (text_[offset_] == '+' || text_[offset_] == '-'))
            {
                ++offset_;
            }

            digit_run();
        }
    }

    void value(unsigned depth)
    {
        if (depth >= max_depth)
        {
            invalid();
        }

        const auto c = peek();
        switch (c)
        {
        case '{':
            object(depth + 1);
            return;
        case '[':
            ++offset_;
            if (!take(']'))
            {
                do
                {
                    value(depth + 1);
                } while (take(','));

                expect(']');
            }

            return;
        case '"':
            string();
            return;
        default:
            break;
        }

        if (c == '-' || digits.find(c) != digits.npos)
        {
            number();
            return;
        }

        for (const auto literal : {"true"sv, "false"sv, "null"sv})
        {
            if (text_.substr(offset_).starts_with(literal))
            {
                offset_ += literal.size();
                return;
            }
        }

        invalid();
    }

    void object(unsigned depth, Fields *fields = nullptr)
    {
        expect('{');
        if (take('}'))
        {
            return;
        }

        do
        {
            const auto key = string();
            expect(':');
            peek();
            const auto start = offset_;
            value(depth);
            if (fields && (key.find('\\') != key.npos ||
                           !fields->emplace(key, text_.substr(start, offset_ - start)).second))
            {
                invalid();
            }
        } while (take(','));

        expect('}');
    }

  public:
    explicit JsonReader(std::string_view text) : text_(text)
    {
    }

    Fields fields()
    {
        Fields result;
        object(0, &result);
        peek();
        if (offset_ != text_.size())
        {
            invalid();
        }

        return result;
    }

    std::vector<Fields> objects()
    {
        expect('[');
        std::vector<Fields> result;
        if (!take(']'))
        {
            do
            {
                object(0, &result.emplace_back());
            } while (take(','));

            expect(']');
        }

        peek();
        if (offset_ != text_.size())
        {
            invalid();
        }

        return result;
    }
};

} // namespace detail

inline Fields json_fields(std::string_view text)
{
    return detail::JsonReader(text).fields();
}

inline std::vector<Fields> json_objects(std::string_view text)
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

inline std::uint64_t unsigned_field(const Fields &fields, std::string_view key, const char *diagnostic)
{
    const auto value = fields.at(key);
    std::uint64_t result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (end != value.data() + value.size() || error != std::errc{})
    {
        throw std::invalid_argument(diagnostic);
    }

    return result;
}

inline std::string_view require_string_field(const Fields &fields, std::string_view key,
                                             std::string_view diagnostic)
{
    const auto value = string_field(fields, key);
    if (!value || value->empty())
    {
        throw std::runtime_error(std::string(diagnostic) + std::string(key));
    }

    return *value;
}

inline bool match_string_fields(const Fields &fields,
                                std::initializer_list<std::pair<std::string_view, std::string_view>> expected,
                                std::string_view diagnostic)
{
    return std::ranges::all_of(expected, [&](const auto &field) {
        return require_string_field(fields, field.first, diagnostic) == field.second;
    });
}

} // namespace dh::json
