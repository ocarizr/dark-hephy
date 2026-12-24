#include "binding_context.hpp"
#include <array>
#include <deque>
#include <fstream>
#include <platform_contracts/paths.hpp>
#include <set>
#include <syntax/grammar.hpp>
#include <utility>

namespace dh::language
{
using syntax::ImportDeclaration;
using syntax::ModuleDeclaration;
using syntax::ModuleMember;
using syntax::VariableDeclaration;

static Error variable_issue(std::string_view file, SourceLocation source, std::string_view message)
{
    return {ErrorCode::InvalidInput, syntax::variable_diagnostic({source, std::string(file)}, message)};
}

Result<std::filesystem::path> checked_module_path(const Located<std::string> &path, std::string_view file)
{
    constexpr std::string_view extension = ".dh";
    auto converted = platform::path_from_utf8(path.value);
    if (!converted)
    {
        return converted;
    }

    const auto &relative = *converted.value_if();
    if (relative.has_root_path() || relative.extension() != extension)
    {
        return Result<std::filesystem::path>::failure(
            variable_issue(file, path.source, "expected a relative .dh module path"));
    }

    return converted;
}

Result<void> insert_import(Imports &imports, const Located<std::string> &alias, ModuleImport import)
{
    if (!imports.try_emplace(alias.value, std::move(import)).second)
    {
        return Result<void>::failure(
            variable_issue(import.source.file, alias.source, "duplicate module alias '" + alias.value + "'"));
    }

    return Result<void>::success();
}

namespace
{
Result<void> read_module_declarations(std::string_view text, std::string_view file, VariableScope &scope,
                                      Imports &imports)
{
    ModuleImport pending;
    auto module = syntax::parse_module(
        text, file,
        {
            .prefix = [&](ModuleDeclaration kind, const Located<std::string> &prefix) -> Result<void> {
                if (kind == ModuleDeclaration::Import)
                {
                    auto checked_module_path_result = checked_module_path(prefix, file);
                    if (auto *error = checked_module_path_result.error_if())
                    {
                        return Result<void>::failure(std::move(*error));
                    }

                    pending = {std::move(*checked_module_path_result.value_if()),
                               {prefix.source, std::string(file)}};
                }
                else if (scope.contains(prefix.value))
                {
                    return Result<void>::failure(
                        variable_issue(file, prefix.source, "duplicate variable '" + prefix.value + "'"));
                }

                return Result<void>::success();
            },
            .member = [&](const ModuleMember &member) -> Result<void> {
                if (const auto *import = std::get_if<ImportDeclaration>(&member))
                {
                    auto insert_import_result = insert_import(imports, import->alias, std::move(pending));
                    if (auto *error = insert_import_result.error_if())
                    {
                        return Result<void>::failure(std::move(*error));
                    }

                    return Result<void>::success();
                }

                const auto *declaration = std::get_if<VariableDeclaration>(&member);
                if (!declaration)
                {
                    return Result<void>::failure({ErrorCode::InvalidState, "Expected a module declaration"});
                }

                const auto &let = *declaration;
                Variable variable{{let.name.source, std::string(file)}, {}, {}, let.exported};
                auto set_initializer_result = set_initializer(variable, let.initializer, file);
                if (auto *error = set_initializer_result.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }

                scope.emplace(let.name.value, std::move(variable));

                return Result<void>::success();
            },
        });
    if (auto *error = module.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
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

Error module_path_error(const VariableSource &source, std::string_view operation,
                        const std::filesystem::path &path)
{
    auto text = platform::path_to_utf8(path);
    if (auto *error = text.error_if())
    {
        return std::move(*error);
    }

    return {ErrorCode::InvalidInput,
            syntax::variable_diagnostic(source, std::string(operation) + " '" + *text.value_if() + "'")};
}

Result<std::string> read_module_bytes(const std::filesystem::path &path, const ModuleImport &import)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
    {
        return Result<std::string>::failure(module_path_error(import.source, "cannot open module", path));
    }

    std::array<char, 4096> buffer{};
    std::string bytes;
    do
    {
        stream.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        bytes.append(buffer.data(), static_cast<size_t>(stream.gcount()));
        if (stream.bad() || (stream.fail() && !stream.eof()))
        {
            return Result<std::string>::failure(module_path_error(import.source, "cannot read module", path));
        }
    } while (!stream.eof());

    return Result<std::string>::success(std::move(bytes));
}

Result<void> read_module(const std::filesystem::path &path, const ModuleImport &import,
                         PendingModule &pending)
{
    auto contents = read_module_bytes(path, import);
    if (auto *error = contents.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto displayed = platform::path_to_utf8(path);
    if (auto *error = displayed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto declarations = read_module_declarations(*contents.value_if(), *displayed.value_if(),
                                                 pending.variables, pending.imports);
    if (!declarations)
    {
        return declarations;
    }

    pending.next = pending.imports.begin();
    return Result<void>::success();
}

} // namespace

Result<BoundImports> bind_modules(Definition &definition, Imports entry_imports,
                                  const std::filesystem::path &entry)
{
    std::error_code status;
    std::filesystem::path entry_path;
    if (!entry_imports.empty())
    {
        if (entry.empty())
        {
            return Result<BoundImports>::failure(
                {ErrorCode::InvalidInput,
                 syntax::variable_diagnostic(entry_imports.begin()->second.source,
                                             "module imports require an entry file path")});
        }

        entry_path = std::filesystem::canonical(entry, status);
        if (status)
        {
            return Result<BoundImports>::failure(
                module_path_error(entry_imports.begin()->second.source, "cannot resolve entry file", entry));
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
                return Result<BoundImports>::success(std::move(current.bound));
            }

            auto bind_variables_result = bind_variables(definition, current.variables, current.bound);
            if (auto *error = bind_variables_result.error_if())
            {
                return Result<BoundImports>::failure(std::move(*error));
            }

            active.erase(current.path);
            pending.pop_back();
            continue;
        }

        const auto &[alias, import] = *current.next++;
        const auto requested = current.path.parent_path() / import.path;
        const auto path = std::filesystem::canonical(requested, status);
        if (status || !std::filesystem::is_regular_file(path, status))
        {
            return Result<BoundImports>::failure(
                module_path_error(import.source, "cannot open module", requested));
        }

        if (active.contains(path))
        {
            return Result<BoundImports>::failure(
                module_path_error(import.source, "cyclic module import", path));
        }

        const auto [module, added] = definition.modules.try_emplace(path);
        current.bound.emplace(alias, &module->second);
        if (added)
        {
            active.insert(path);
            auto read_module_result =
                read_module(path, import, pending.emplace_back(path, module->second, Imports{}));
            if (auto *error = read_module_result.error_if())
            {
                return Result<BoundImports>::failure(std::move(*error));
            }
        }
    }
}
} // namespace dh::language
