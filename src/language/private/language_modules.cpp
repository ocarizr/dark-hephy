#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "language_binding.hpp"
#include <darkhephy/syntax/grammar.hpp>
#include <deque>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace dh::language
{
using syntax::ImportDeclaration;
using syntax::ModuleDeclaration;
using syntax::ModuleMember;
using syntax::VariableDeclaration;

[[noreturn]] static void variable_issue(std::string_view file, SourceLocation source,
                                        std::string_view message)
{
    throw std::invalid_argument(syntax::variable_diagnostic({source, std::string(file)}, message));
}

std::filesystem::path checked_module_path(const Located<std::string> &path, std::string_view file)
{
    constexpr std::string_view extension = ".dh";
    auto relative = from_utf8(path.value);
    if (relative.has_root_path() || relative.extension() != extension)
    {
        variable_issue(file, path.source, "expected a relative .dh module path");
    }

    return relative;
}

void insert_import(Imports &imports, const Located<std::string> &alias, ModuleImport import)
{
    if (!imports.try_emplace(alias.value, std::move(import)).second)
    {
        variable_issue(import.source.file, alias.source, "duplicate module alias '" + alias.value + "'");
    }
}

namespace
{
void read_module_declarations(std::string_view text, std::string_view file, VariableScope &scope,
                              Imports &imports)
{
    ModuleImport pending;
    syntax::parse_module(
        text, file,
        {
            .prefix =
                [&](ModuleDeclaration kind, const Located<std::string> &prefix) {
                    if (kind == ModuleDeclaration::Import)
                    {
                        pending = {checked_module_path(prefix, file), {prefix.source, std::string(file)}};
                    }
                    else if (scope.contains(prefix.value))
                    {
                        variable_issue(file, prefix.source, "duplicate variable '" + prefix.value + "'");
                    }
                },
            .member =
                [&](const ModuleMember &member) {
                    if (const auto *import = std::get_if<ImportDeclaration>(&member))
                    {
                        insert_import(imports, import->alias, std::move(pending));
                        return;
                    }

                    const auto &let = std::get<VariableDeclaration>(member);
                    Variable variable{{let.name.source, std::string(file)}, {}, {}, let.exported};
                    set_initializer(variable, let.initializer, file);
                    scope.emplace(let.name.value, std::move(variable));
                },
        });
}

struct PendingModule
{
    PendingModule(std::filesystem::path path, VariableScope &variables, Imports imports)
        : path(std::move(path)), variables(variables), imports(std::move(imports))
    {
    }

    std::filesystem::path path;
    VariableScope &variables;
    Imports imports;
    Imports::const_iterator next = imports.begin();
    BoundImports bound{};
};

void read_module(const std::filesystem::path &path, const ModuleImport &import, PendingModule &pending)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
    {
        throw std::invalid_argument(
            syntax::variable_diagnostic(import.source, "cannot open module '" + path_utf8(path) + "'"));
    }

    std::ostringstream contents;
    contents << stream.rdbuf();
    if (contents.bad())
    {
        throw std::invalid_argument(
            syntax::variable_diagnostic(import.source, "cannot read module '" + path_utf8(path) + "'"));
    }

    read_module_declarations(contents.str(), path_utf8(path), pending.variables, pending.imports);
    pending.next = pending.imports.begin();
}

} // namespace

BoundImports bind_modules(Definition &definition, Imports entry_imports, const std::filesystem::path &entry)
{
    std::error_code error;
    std::filesystem::path entry_path;
    if (!entry_imports.empty())
    {
        if (entry.empty())
        {
            throw std::invalid_argument(syntax::variable_diagnostic(
                entry_imports.begin()->second.source, "module imports require an entry file path"));
        }

        entry_path = std::filesystem::canonical(entry, error);
        if (error)
        {
            throw std::invalid_argument(
                syntax::variable_diagnostic(entry_imports.begin()->second.source,
                                            "cannot resolve entry file '" + path_utf8(entry) + "'"));
        }
    }

    std::set<std::filesystem::path> active{entry_path};
    std::deque<PendingModule> pending;
    pending.emplace_back(entry_path, definition.globals, std::move(entry_imports));
    while (true)
    {
        auto &current = pending.back();
        if (current.next == current.imports.end())
        {
            if (pending.size() == 1)
            {
                return std::move(current.bound);
            }

            bind_variables(definition, current.variables, current.bound);
            active.erase(current.path);
            pending.pop_back();
            continue;
        }

        const auto &[alias, import] = *current.next++;
        const auto requested = current.path.parent_path() / import.path;
        const auto path = std::filesystem::canonical(requested, error);
        if (error || !std::filesystem::is_regular_file(path, error))
        {
            throw std::invalid_argument(syntax::variable_diagnostic(
                import.source, "cannot open module '" + path_utf8(requested) + "'"));
        }

        if (active.contains(path))
        {
            throw std::invalid_argument(
                syntax::variable_diagnostic(import.source, "cyclic module import '" + path_utf8(path) + "'"));
        }

        const auto [module, added] = definition.modules.try_emplace(path);
        current.bound.emplace(alias, &module->second);
        if (added)
        {
            active.insert(path);
            read_module(path, import, pending.emplace_back(path, module->second, Imports{}));
        }
    }
}
} // namespace dh::language
