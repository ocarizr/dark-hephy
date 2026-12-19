#pragma once
#include "language_entry.hpp"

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
    void receive(const EntryEvent &event);
    Definition finish();

  private:
    std::string_view file;
    Imports &imports;
    FieldReads &reads;
    Definition result;
    ModuleImport pending_import;

    static std::string spelling(const Located<Initializer> &value);
    static const EntryNode &named(const EntryEvent &event);
    [[noreturn]] void error(const EntryEvent &event, std::string_view message,
                            std::optional<SourceLocation> source = {}) const;

    bool deferred(const Located<Initializer> &value);
    Located<std::string> string(const Located<Initializer> &value);

    template <typename T> Located<T> reference(const Located<Initializer> &value)
    {
        auto text = string(value);
        return {T{std::move(text.value)}, text.source};
    }

    template <typename Enum> Located<Enum> option(const EntryEvent &event, ValueType type)
    {
        const auto &value = *event.node->value;
        if (deferred(value))
        {
            return {{}, value.source};
        }

        if (const auto member = typed_enum(type, spelling(value)))
        {
            return {std::get<Enum>(*member), value.source};
        }

        error(event, "unknown build " + std::string(type_name(type)) + ": " + spelling(value), value.source);
    }

    void require_engine(const EntryEvent &event);
    void engine(const EntryEvent &event);
    void engine_field(const EntryEvent &event);
    void open_resource(const EntryEvent &event);
    void binding(const EntryEvent &event, VariableScope &scope);
    void import(const EntryEvent &event);
    void parameter_field(const EntryEvent &event, Variable &parameter);
    void pipeline(const EntryEvent &event);
    void step_value(const EntryEvent &event, Step &step);
    void build_option(const EntryEvent &event, Step &step);
    void package_option(const EntryEvent &event, PackageOptions &package);
    void bundle_option(const EntryEvent &event, EditorBundleOptions &bundle);
    Located<PackageArchive> archive(const EntryEvent &event);
    void store(const EntryEvent &event);
    void store_field(const EntryEvent &event, StoreResource &store);
    void http_field(const EntryEvent &event, HttpStore &http);
    void http_property(const EntryEvent &event, HttpStore &http);
    artifacts::HttpMethod http_method(const EntryEvent &event);
    void validate_store(const EntryEvent &event, const StoreResource &store);
    void validate_http(const EntryEvent &event, const HttpStore &http);
    void validate_http_store(const EntryEvent &event, const StoreResource &store);
    void environment(const EntryEvent &event);
    void environment_requirement(const EntryEvent &event, EnvironmentDeclaration &environment);
    void content_policy(const EntryEvent &event);
    void policy_field(const EntryEvent &event, content::Policy &policy);
    void secret(const EntryEvent &event);
};
} // namespace dh::language
