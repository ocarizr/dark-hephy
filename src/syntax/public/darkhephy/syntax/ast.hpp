#pragma once
#include <cstdint>
#include <darkhephy/models/source_location.hpp>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace dh
{
inline constexpr std::string_view definition_format_version = "1";

enum class DefinitionEdition
{
    Format1,
    Format2,
};

struct VariableSource
{
    SourceLocation span;
    std::string file;
};

struct VariableReference
{
    std::string alias;
    std::string name;
    VariableSource source;
};

struct Interpolation
{
    size_t literal_offset;
    VariableReference reference;
};

struct StringTemplate
{
    std::string literal;
    std::vector<Interpolation> interpolations;
};
} // namespace dh

namespace dh::syntax
{
struct BareInitializer
{
    std::string spelling;
};

using ScalarLiteral = std::variant<std::string, bool, std::int64_t>;
using Initializer =
    std::variant<ScalarLiteral, BareInitializer, Located<std::string>, VariableReference, StringTemplate>;

struct ImportDeclaration
{
    Located<std::string> path;
    Located<std::string> alias;
};

struct VariableDeclaration
{
    Located<std::string> name;
    Located<Initializer> initializer;
    bool exported;
};

using ModuleMember = std::variant<ImportDeclaration, VariableDeclaration>;
using Module = std::vector<ModuleMember>;
} // namespace dh::syntax
