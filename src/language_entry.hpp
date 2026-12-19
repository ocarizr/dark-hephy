#pragma once
#include "language_types.hpp"
#include <darkhephy/syntax/entry.hpp>

namespace dh::language
{
struct ModuleImport
{
    std::filesystem::path path;
    VariableSource source;
};

using Imports = std::map<std::string, ModuleImport, std::less<>>;
using FieldReads = std::map<size_t, std::variant<VariableReference, StringTemplate>>;

std::filesystem::path checked_module_path(const Located<std::string> &path, std::string_view file);
void insert_import(Imports &imports, const Located<std::string> &alias, ModuleImport import);

Definition read_entry(std::string_view text, std::string_view file, Imports &imports, FieldReads &reads);
} // namespace dh::language
