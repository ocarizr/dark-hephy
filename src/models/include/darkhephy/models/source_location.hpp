#pragma once
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace dh
{
enum class SourceToken
{
    Unspecified,
    Identifier,
    String,
    Reference,
    VariableReference,
    StringTemplate,
    UnboundInput,
    Boolean,
    Integer,
    Array,
    Object,
    End,
    Other,
};

struct SourceLocation
{
    std::size_t byte = 0;
    std::size_t length = 0;
    SourceToken token = SourceToken::Unspecified;
    bool operator==(const SourceLocation &) const = default;
};

inline std::string at_source(SourceLocation source, std::string_view message)
{
    if (source.byte != 0)
    {
        return "byte " + std::to_string(source.byte) + ": " + std::string(message);
    }

    return std::string(message);
}

template <typename T> struct Located
{
    T value;
    SourceLocation source;
    bool operator==(const Located &) const = default;
};

inline bool unbound(SourceLocation source)
{
    return source.token == SourceToken::UnboundInput;
}

template <typename T> bool bound(const std::optional<Located<T>> &field)
{
    return field && !unbound(field->source);
}
} // namespace dh
