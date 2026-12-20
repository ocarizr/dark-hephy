#include "darkhephy/environment/environment.hpp"
#include "language_entry_projection.hpp"
#include <stdexcept>

namespace dh::language
{
namespace
{
using Kind = EntryKind;
using Stage = EntryStage;

bool has(const EntryNode &node, Kind kind)
{
    return std::ranges::find(node.children, kind, &EntryNode::kind) != node.children.end();
}

bool is_deferred(SourceLocation source)
{
    return source.token == SourceToken::VariableReference || source.token == SourceToken::StringTemplate;
}
} // namespace

void EntryProjection::store(const EntryEvent &event)
{
    if (event.stage == Stage::Keyword)
    {
        return;
    }

    const auto &name = *event.root->name;
    const auto &node = *event.node;
    if (event.stage == Stage::Open && node.kind == Kind::Store)
    {
        if (!result.stores.try_emplace(name.value).second)
        {
            error(event, "duplicate store: " + name.value, name.source);
        }

        return;
    }

    auto &store = result.stores.at(name.value);
    if (event.stage == Stage::Value)
    {
        store_field(event, store);
    }
    else if (event.stage == Stage::Close && node.kind == Kind::Store)
    {
        validate_store(event, store);
    }
    else if (event.stage == Stage::Open && (node.kind == Kind::Body || node.kind == Kind::Headers) &&
             !store.http)
    {
        store.http.emplace();
    }
}

void EntryProjection::store_field(const EntryEvent &event, StoreResource &store)
{
    const auto &node = *event.node;
    switch (node.kind)
    {
    case Kind::Provider:
    case Kind::Path: {
        auto field = string(*node.value);
        if (field.value.empty() && !is_deferred(field.source))
        {
            error(event, "expected a nonempty store field", field.source);
        }

        (node.kind == Kind::Provider ? store.provider : store.path) = std::move(field);
        break;
    }
    case Kind::Credential:
        store.credential = string(*node.value);
        break;
    case Kind::Transfer: {
        const auto transfer = spelling(*node.value);
        if (transfer != "copy" && transfer != "move")
        {
            error(event, "unknown directory transfer: " + transfer, node.value->source);
        }

        store.archive.transfer =
            transfer == "move" ? artifacts::DirectoryTransfer::Move : artifacts::DirectoryTransfer::Copy;
        break;
    }
    case Kind::Latest:
        store.archive.latest = std::get<bool>(std::get<ScalarLiteral>(node.value->value));
        break;
    default:
        if (!store.http)
        {
            store.http.emplace();
        }

        http_field(event, *store.http);
        break;
    }
}

void EntryProjection::http_field(const EntryEvent &event, HttpStore &http)
{
    const auto &node = *event.node;
    const auto &value = *node.value;
    auto &options = http.options;
    switch (node.kind)
    {
    case Kind::Endpoint:
        options.endpoint = spelling(value);
        break;
    case Kind::Method:
        options.method = http_method(event);
        break;
    case Kind::Authorization:
        http.authorization = string(value);
        break;
    case Kind::FileField:
        options.file_field = spelling(value);
        break;
    case Kind::MetadataField:
        options.metadata_field = spelling(value);
        break;
    case Kind::DigestHeader:
        options.digest_header = spelling(value);
        break;
    case Kind::SizeHeader:
        options.size_header = spelling(value);
        break;
    case Kind::Encoding:
        if (spelling(value) != "json")
        {
            error(event, "HTTP encoding must be json when specified");
        }

        options.json = true;
        break;
    case Kind::Header: {
        const auto header = spelling(value);
        if (!artifacts::valid_custom_header(node.name->value, header) ||
            !options.headers.emplace(node.name->value, header).second)
        {
            error(event, "Invalid or duplicate HTTP request header");
        }

        break;
    }
    case Kind::Property:
        http_property(event, http);
        break;
    default:
        throw std::logic_error("Expected an HTTP store field");
    }
}

artifacts::HttpMethod EntryProjection::http_method(const EntryEvent &event)
{
    const auto &value = *event.node->value;
    const auto method = spelling(value);
    if (method != "post" && method != "put")
    {
        error(event, "HTTP method must be post or put", value.source);
    }

    return method == "post" ? artifacts::HttpMethod::Post : artifacts::HttpMethod::Put;
}

void EntryProjection::http_property(const EntryEvent &event, HttpStore &http)
{
    const auto &node = *event.node;
    const auto &value = *node.value;
    Located<std::variant<VariableValue, BuildContextVariable>> property;
    if (std::holds_alternative<VariableReference>(value.value))
    {
        deferred(value);
        property.source = value.source;
    }
    else if (const auto *scalar = std::get_if<ScalarLiteral>(&value.value))
    {
        property = {lower_scalar(*scalar), {value.source.byte}};
    }
    else
    {
        error(event, "Expected a public scalar or variable in HTTP body", value.source);
    }

    if (!http.body.emplace(node.name->value, std::move(property)).second)
    {
        error(event, "Duplicate HTTP body property");
    }
}

void EntryProjection::validate_store(const EntryEvent &event, const StoreResource &store)
{
    const auto &node = *event.root;
    const bool format_two = event.edition == DefinitionEdition::Format2;
    if (store.provider.value == artifacts::perforce_provider)
    {
        if (!format_two || store.path.source.token != SourceToken::String ||
            !artifacts::valid_depot_path(store.path.value) || node.children.size() != 2)
        {
            error(event, "Perforce store requires format 2 and a literal depot path");
        }

        return;
    }

    if (store.provider.value == artifacts::http_provider && format_two)
    {
        validate_http_store(event, store);
        validate_http(event, *store.http);
        return;
    }

    if (store.http)
    {
        error(event, "HTTP fields require provider = http");
    }

    if (!has(node, Kind::Provider) || !has(node, Kind::Path))
    {
        if (format_two)
        {
            error(event, has(node, Kind::Provider) ? "missing required field: path"
                                                   : "missing required field: provider");
        }

        error(event, "store requires provider and path");
    }
}

void EntryProjection::validate_http_store(const EntryEvent &event, const StoreResource &store)
{
    const auto &node = *event.root;
    if (!store.http || !has(node, Kind::Method) ||
        !artifacts::valid_http_endpoint(store.http->options.endpoint) || has(node, Kind::Path) ||
        has(node, Kind::Transfer) || has(node, Kind::Latest) || has(node, Kind::Credential))
    {
        error(event, "HTTP store requires a literal HTTPS endpoint and method");
    }
}

namespace
{
bool valid_http_body_fields(const EntryNode &node, const HttpStore &store)
{
    const auto &options = store.options;
    return !(has(node, Kind::Body) && options.file_field.empty()) &&
           (!has(node, Kind::FileField) || artifacts::valid_http_field(options.file_field)) &&
           (!options.json || (!options.file_field.empty() && !store.body.contains(options.file_field))) &&
           (!has(node, Kind::MetadataField) || (!options.json && !options.file_field.empty())) &&
           artifacts::valid_http_field(options.metadata_field) &&
           (options.json || options.metadata_field != options.file_field);
}
} // namespace

void EntryProjection::validate_http(const EntryEvent &event, const HttpStore &http)
{
    if (!valid_http_body_fields(*event.root, http) ||
        !artifacts::valid_http_field(http.options.digest_header) ||
        !artifacts::valid_http_field(http.options.size_header))
    {
        error(event, "Invalid HTTP body fields or response header contract");
    }
}

void EntryProjection::environment(const EntryEvent &event)
{
    if (event.stage == Stage::Keyword)
    {
        return;
    }

    const auto &node = *event.node;
    const auto &name = *event.root->name;
    if (node.kind == Kind::Environment)
    {
        if (event.stage == Stage::Open &&
            !result.environments.try_emplace(name.value, EnvironmentDeclaration{name.source, {}, {}}).second)
        {
            error(event, "duplicate environment '" + name.value + "'", name.source);
        }

        return;
    }

    auto &environment = result.environments.at(name.value);
    if (node.kind == Kind::Parent)
    {
        environment.parent = reference<environment::RecipeId>(*node.value);
    }
    else if (event.stage == Stage::Open || event.stage == Stage::Value)
    {
        environment_requirement(event, environment);
    }
}

void EntryProjection::environment_requirement(const EntryEvent &event, EnvironmentDeclaration &environment)
{
    const auto &node = *event.node;
    const auto kind =
        node.kind == Kind::Tool ? environment::RequirementKind::tool : environment::RequirementKind::sdk;
    environment::RequirementId id{kind, node.name->value};
    if (event.stage == Stage::Open)
    {
        if (environment.requirements.contains(id))
        {
            const auto spelling = node.kind == Kind::Tool ? "tool" : "sdk";
            error(event, "duplicate " + std::string(spelling) + " requirement '" + id.name + "'",
                  node.name->source);
        }

        return;
    }

    const auto version = string(*node.value);
    if (is_deferred(version.source))
    {
        environment.requirements.emplace(std::move(id),
                                         EnvironmentRequirement{node.name->source, {{}, version.source}});
        return;
    }

    if (const auto parsed = environment::parse_version(version.value))
    {
        environment.requirements.emplace(
            std::move(id), EnvironmentRequirement{node.name->source, {*parsed, version.source}});
        return;
    }

    error(event, "expected a version with one to four unsigned 32-bit decimal components", version.source);
}

namespace
{
Kind policy_kind(content::PolicyField field)
{
    switch (field)
    {
    case content::PolicyField::EditorContent:
        return Kind::EditorContent;
    case content::PolicyField::RestrictedContent:
        return Kind::RestrictedContent;
    case content::PolicyField::UnlistedMaps:
        return Kind::UnlistedMaps;
    case content::PolicyField::RestrictedPaths:
        return Kind::RestrictedPaths;
    case content::PolicyField::AllowedPaths:
        return Kind::AllowedPaths;
    }

    throw std::logic_error("Unknown content policy field");
}

SourceLocation policy_location(const EntryNode &policy, const content::Issue &issue, SourceLocation cursor)
{
    if (issue.field)
    {
        const auto field = std::ranges::find(policy.children, policy_kind(*issue.field), &EntryNode::kind);
        if (field != policy.children.end())
        {
            return issue.path_index ? field->children.at(*issue.path_index).source : field->source;
        }
    }

    return cursor;
}
} // namespace

void EntryProjection::content_policy(const EntryEvent &event)
{
    if (event.stage == Stage::Keyword)
    {
        return;
    }

    const auto &name = *event.root->name;
    if (event.stage == Stage::Open)
    {
        if (!result.content_policies.try_emplace(name.value, Located<content::Policy>{{}, name.source})
                 .second)
        {
            error(event, "duplicate content_policy '" + name.value + "'", name.source);
        }

        return;
    }

    auto &policy = result.content_policies.at(name.value).value;
    if (event.stage == Stage::Value)
    {
        policy_field(event, policy);
    }
    else if (event.stage == Stage::Close)
    {
        auto normalized = content::normalize_policy(std::move(policy));
        if (const auto *issue = std::get_if<content::Issue>(&normalized))
        {
            error(event, issue->message, policy_location(*event.root, *issue, event.cursor));
        }

        policy = std::get<content::Policy>(std::move(normalized));
    }
}

void EntryProjection::policy_field(const EntryEvent &event, content::Policy &policy)
{
    const auto &node = *event.node;
    if (node.kind == Kind::RestrictedPaths || node.kind == Kind::AllowedPaths)
    {
        auto &paths = node.kind == Kind::RestrictedPaths ? policy.restricted_paths : policy.allowed_paths;
        for (const auto &path : node.children)
        {
            paths.push_back(spelling(*path.value));
        }

        return;
    }

    const auto literal = spelling(*node.value);
    const auto severity = content::parse_severity(literal);
    if (!severity)
    {
        error(event, "unknown content policy severity '" + literal + "'; expected ignore, report or block",
              node.value->source);
    }

    switch (node.kind)
    {
    case Kind::EditorContent:
        policy.editor_content = *severity;
        break;
    case Kind::RestrictedContent:
        policy.restricted_content = *severity;
        break;
    case Kind::UnlistedMaps:
        policy.unlisted_maps = *severity;
        break;
    default:
        throw std::logic_error("Expected a content policy severity");
    }
}

void EntryProjection::secret(const EntryEvent &event)
{
    if (event.stage != Stage::Open && event.stage != Stage::Value)
    {
        return;
    }

    const auto &name = *event.root->name;
    const bool store = event.root->kind == Kind::SecretStore;
    if (event.stage == Stage::Open)
    {
        if (store ? result.secret_stores.contains(name.value) : result.secret_inputs.contains(name.value))
        {
            error(event,
                  std::string(store ? "duplicate secret store '" : "duplicate secret input '") + name.value +
                      "'",
                  name.source);
        }

        return;
    }

    const auto &value = *event.node->value;
    auto text = spelling(value);
    if (store)
    {
        const auto provider = secret_provider(text);
        if (!provider)
        {
            error(event, "unsupported secret store provider");
        }

        result.secret_stores.emplace(name.value, Located<SecretProvider>{*provider, value.source});
    }
    else
    {
        if (text == environment::engine_default_recipe)
        {
            error(event, "expected an unqualified secret alias", value.source);
        }

        result.secret_inputs.emplace(name.value, Located<std::string>{std::move(text), value.source});
    }
}
} // namespace dh::language
