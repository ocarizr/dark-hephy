#pragma once
#include "types.hpp"
#include <syntax/entry.hpp>

namespace dh::language
{
struct ModuleImport
{
    std::filesystem::path path;
    VariableSource source;
};

using Imports = std::map<std::string, ModuleImport, std::less<>>;
using FieldReads = std::map<size_t, std::variant<VariableReference, StringTemplate>>;

Result<std::filesystem::path> checked_module_path(const Located<std::string> &path, std::string_view file);
Result<void> insert_import(Imports &imports, const Located<std::string> &alias, ModuleImport import);

Result<Definition> read_entry(std::string_view text, std::string_view file, Imports &imports,
                              FieldReads &reads);
} // namespace dh::language
