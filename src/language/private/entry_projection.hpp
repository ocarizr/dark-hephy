#pragma once
#include "entry_binding.hpp"

namespace dh::language
{
using syntax::EntryEvent;
using syntax::EntryKind;
using syntax::EntryNode;
using syntax::EntryStage;
using EntryIssues = std::map<content::PolicyField, SourceLocation>;
using EntryPathIssues = std::map<content::PolicyField, std::vector<SourceLocation>>;

class EntryProjection
{
  public:
    EntryProjection(std::string_view file, Imports &imports, FieldReads &reads);
    Result<void> receive(const EntryEvent &event);
    Definition finish();

  private:
    std::string_view file;
    Imports &imports;
    FieldReads &reads;
    Definition result;
    ModuleImport pending_import;

    static Result<std::string> spelling(const Located<Initializer> &value);
    static Result<bool> read_boolean(const Located<Initializer> &value);
    Error error(const EntryEvent &event, std::string_view message,
                std::optional<SourceLocation> source = {}) const;

    bool deferred(const Located<Initializer> &value);
    Result<Located<std::string>> string(const Located<Initializer> &value);

    template <typename Field, typename Value>
    static Result<void> assign_field(Field &field, Result<Value> value)
    {
        if (auto *error = value.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        field = std::move(*value.value_if());
        return Result<void>::success();
    }

    template <typename T> Result<Located<T>> reference(const Located<Initializer> &value)
    {
        auto string_result = string(value);
        if (auto *error = string_result.error_if())
        {
            return Result<Located<T>>::failure(std::move(*error));
        }

        auto text = std::move(*string_result.value_if());
        return Result<Located<T>>::success(Located<T>{T{std::move(text.value)}, text.source});
    }

    template <typename Enum> Result<Located<Enum>> option(const EntryEvent &event, ValueType type)
    {
        const auto &value = *event.node->value;
        if (deferred(value))
        {
            return Result<Located<Enum>>::success(Located<Enum>{{}, value.source});
        }

        auto spelling_result = spelling(value);
        if (auto *error = spelling_result.error_if())
        {
            return Result<Located<Enum>>::failure(std::move(*error));
        }

        const auto text = std::move(*spelling_result.value_if());
        auto typed_enum_result = typed_enum(type, text);
        if (auto *error = typed_enum_result.error_if())
        {
            return Result<Located<Enum>>::failure(std::move(*error));
        }

        const auto member = std::move(*typed_enum_result.value_if());
        if (member)
        {
            if (const auto *selected = std::get_if<Enum>(&*member))
            {
                return Result<Located<Enum>>::success(Located<Enum>{*selected, value.source});
            }

            return Result<Located<Enum>>::failure({ErrorCode::InvalidState, "Unexpected build option type"});
        }

        auto type_name_result = type_name(type);
        if (auto *error = type_name_result.error_if())
        {
            return Result<Located<Enum>>::failure(std::move(*error));
        }

        const auto expected = std::move(*type_name_result.value_if());
        return Result<Located<Enum>>::failure(
            error(event, "unknown build " + std::string(expected) + ": " + text, value.source));
    }

    Result<void> require_engine(const EntryEvent &event);
    Result<void> engine(const EntryEvent &event);
    Result<void> engine_field(const EntryEvent &event);
    void open_resource(const EntryEvent &event);
    Result<void> binding(const EntryEvent &event, VariableScope &scope);
    Result<void> import(const EntryEvent &event);
    Result<void> parameter_field(const EntryEvent &event, Variable &parameter);
    Result<void> pipeline(const EntryEvent &event);
    Result<void> step_value(const EntryEvent &event, Step &step);
    Result<void> build_option(const EntryEvent &event, Step &step);
    Result<void> package_option(const EntryEvent &event, PackageOptions &package);
    Result<void> package_scenes(const EntryNode &node, PackageOptions &package);
    Result<void> package_container(const EntryEvent &event, PackageOptions &package);
    Result<void> package_strict(const EntryNode &node, PackageOptions &package);
    Result<void> bundle_option(const EntryEvent &event, EditorBundleOptions &bundle);
    Result<Located<PackageArchive>> archive(const EntryEvent &event);
    Result<void> store(const EntryEvent &event);
    Result<void> store_field(const EntryEvent &event, StoreResource &store);
    Result<void> directory_field(const EntryEvent &event, StoreResource &store);
    Result<void> http_field(const EntryEvent &event, HttpStore &http);
    Result<void> http_property(const EntryEvent &event, HttpStore &http);
    Result<artifacts::HttpMethod> http_method(const EntryEvent &event);
    Result<void> validate_store(const EntryEvent &event, const StoreResource &store);
    Result<void> validate_http(const EntryEvent &event, const HttpStore &http);
    Result<void> validate_http_store(const EntryEvent &event, const StoreResource &store);
    Result<void> environment(const EntryEvent &event);
    Result<void> environment_requirement(const EntryEvent &event, EnvironmentDeclaration &environment);
    Result<void> content_policy(const EntryEvent &event);
    Result<void> policy_field(const EntryEvent &event, content::Policy &policy);
    Result<void> secret(const EntryEvent &event);
};
} // namespace dh::language
