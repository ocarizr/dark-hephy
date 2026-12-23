#include "entry_projection.hpp"
#include <environment/requirements_and_recipes.hpp>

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

Result<void> EntryProjection::store(const EntryEvent &event)
{
    if (event.stage == Stage::Keyword)
    {
        return Result<void>::success();
    }

    const auto &name = *event.root->name;
    const auto &node = *event.node;
    if (event.stage == Stage::Open && node.kind == Kind::Store)
    {
        if (!result.stores.try_emplace(name.value).second)
        {
            return Result<void>::failure(error(event, "duplicate store: " + name.value, name.source));
        }

        return Result<void>::success();
    }

    const auto found = result.stores.find(name.value);
    if (found == result.stores.end())
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing store declaration"});
    }

    auto &store = found->second;
    if (event.stage == Stage::Value)
    {
        auto store_field_result = store_field(event, store);
        if (auto *error = store_field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }
    else if (event.stage == Stage::Close && node.kind == Kind::Store)
    {
        auto validate_store_result = validate_store(event, store);
        if (auto *error = validate_store_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }
    else if (event.stage == Stage::Open && (node.kind == Kind::Body || node.kind == Kind::Headers) &&
             !store.http)
    {
        store.http.emplace();
    }

    return Result<void>::success();
}

Result<void> EntryProjection::store_field(const EntryEvent &event, StoreResource &store)
{
    const auto &node = *event.node;
    switch (node.kind)
    {
    case Kind::Provider:
    case Kind::Path: {
        auto string_2_result = string(*node.value);
        if (auto *error = string_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto field = std::move(*string_2_result.value_if());
        if (field.value.empty() && !is_deferred(field.source))
        {
            return Result<void>::failure(error(event, "expected a nonempty store field", field.source));
        }

        (node.kind == Kind::Provider ? store.provider : store.path) = std::move(field);
        break;
    }
    case Kind::Credential:
        return assign_field(store.credential, string(*node.value));
    case Kind::Transfer:
    case Kind::Latest:
        return directory_field(event, store);
    default: {
        if (!store.http)
        {
            store.http.emplace();
        }

        auto http_field_result = http_field(event, *store.http);
        if (auto *error = http_field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        break;
    }
    }

    return Result<void>::success();
}

Result<void> EntryProjection::directory_field(const EntryEvent &event, StoreResource &store)
{
    const auto &node = *event.node;
    if (node.kind == Kind::Latest)
    {
        return assign_field(store.archive.latest, read_boolean(*node.value));
    }

    auto spelling_result = spelling(*node.value);
    if (auto *error = spelling_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &transfer = *spelling_result.value_if();
    if (transfer != "copy" && transfer != "move")
    {
        return Result<void>::failure(
            error(event, "unknown directory transfer: " + transfer, node.value->source));
    }

    store.archive.transfer =
        transfer == "move" ? artifacts::DirectoryTransfer::Move : artifacts::DirectoryTransfer::Copy;
    return Result<void>::success();
}

Result<void> EntryProjection::validate_store(const EntryEvent &event, const StoreResource &store)
{
    const auto &node = *event.root;
    const bool format_two = event.edition == DefinitionEdition::Format2;
    if (store.provider.value == artifacts::perforce_provider)
    {
        if (!format_two || store.path.source.token != SourceToken::String ||
            !artifacts::valid_depot_path(store.path.value) || node.children.size() != 2)
        {
            return Result<void>::failure(
                error(event, "Perforce store requires format 2 and a literal depot path"));
        }

        return Result<void>::success();
    }

    if (store.provider.value == artifacts::http_provider && format_two)
    {
        auto validate_http_store_result = validate_http_store(event, store);
        if (auto *error = validate_http_store_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto validate_http_result = validate_http(event, *store.http);
        if (auto *error = validate_http_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::success();
    }

    if (store.http)
    {
        return Result<void>::failure(error(event, "HTTP fields require provider = http"));
    }

    if (!has(node, Kind::Provider) || !has(node, Kind::Path))
    {
        if (format_two)
        {
            return Result<void>::failure(error(event, has(node, Kind::Provider)
                                                          ? "missing required field: path"
                                                          : "missing required field: provider"));
        }

        return Result<void>::failure(error(event, "store requires provider and path"));
    }

    return Result<void>::success();
}

Result<void> EntryProjection::environment(const EntryEvent &event)
{
    if (event.stage == Stage::Keyword)
    {
        return Result<void>::success();
    }

    const auto &node = *event.node;
    const auto &name = *event.root->name;
    if (node.kind == Kind::Environment)
    {
        if (event.stage == Stage::Open &&
            !result.environments.try_emplace(name.value, EnvironmentDeclaration{name.source, {}, {}}).second)
        {
            return Result<void>::failure(
                error(event, "duplicate environment '" + name.value + "'", name.source));
        }

        return Result<void>::success();
    }

    const auto found = result.environments.find(name.value);
    if (found == result.environments.end())
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing environment declaration"});
    }

    auto &environment = found->second;
    if (node.kind == Kind::Parent)
    {
        auto reference_result = reference<environment::RecipeId>(*node.value);
        if (auto *error = reference_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        environment.parent = std::move(*reference_result.value_if());
    }
    else if (event.stage == Stage::Open || event.stage == Stage::Value)
    {
        auto environment_requirement_result = environment_requirement(event, environment);
        if (auto *error = environment_requirement_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return Result<void>::success();
}

Result<void> EntryProjection::environment_requirement(const EntryEvent &event,
                                                      EnvironmentDeclaration &environment)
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
            return Result<void>::failure(
                error(event, "duplicate " + std::string(spelling) + " requirement '" + id.name + "'",
                      node.name->source));
        }

        return Result<void>::success();
    }

    auto string_result = string(*node.value);
    if (auto *error = string_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto version = std::move(*string_result.value_if());
    if (is_deferred(version.source))
    {
        environment.requirements.emplace(std::move(id),
                                         EnvironmentRequirement{node.name->source, {{}, version.source}});
        return Result<void>::success();
    }

    if (const auto parsed = environment::parse_version(version.value))
    {
        environment.requirements.emplace(
            std::move(id), EnvironmentRequirement{node.name->source, {*parsed, version.source}});
        return Result<void>::success();
    }

    return Result<void>::failure(error(
        event, "expected a version with one to four unsigned 32-bit decimal components", version.source));

    return Result<void>::success();
}

namespace
{
Result<Kind> policy_kind(content::PolicyField field)
{
    switch (field)
    {
    case content::PolicyField::EditorContent:
        return Result<Kind>::success(Kind::EditorContent);
    case content::PolicyField::RestrictedContent:
        return Result<Kind>::success(Kind::RestrictedContent);
    case content::PolicyField::UnlistedMaps:
        return Result<Kind>::success(Kind::UnlistedMaps);
    case content::PolicyField::RestrictedPaths:
        return Result<Kind>::success(Kind::RestrictedPaths);
    case content::PolicyField::AllowedPaths:
        return Result<Kind>::success(Kind::AllowedPaths);
    }

    return Result<Kind>::failure({ErrorCode::InvalidState, "Unknown content policy field"});
}

Result<SourceLocation> policy_location(const EntryNode &policy, const content::Issue &issue,
                                       SourceLocation cursor)
{
    if (issue.field)
    {
        auto policy_kind_result = policy_kind(*issue.field);
        if (auto *error = policy_kind_result.error_if())
        {
            return Result<SourceLocation>::failure(std::move(*error));
        }

        const auto kind = std::move(*policy_kind_result.value_if());
        const auto field = std::ranges::find(policy.children, kind, &EntryNode::kind);
        if (field != policy.children.end())
        {
            if (issue.path_index)
            {
                if (*issue.path_index >= field->children.size())
                {
                    return Result<SourceLocation>::failure(
                        {ErrorCode::InvalidState, "Invalid content policy path index"});
                }

                return Result<SourceLocation>::success(field->children[*issue.path_index].source);
            }

            return Result<SourceLocation>::success(field->source);
        }
    }

    return Result<SourceLocation>::success(cursor);
}
} // namespace

Result<void> EntryProjection::content_policy(const EntryEvent &event)
{
    if (event.stage == Stage::Keyword)
    {
        return Result<void>::success();
    }

    const auto &name = *event.root->name;
    if (event.stage == Stage::Open)
    {
        if (!result.content_policies.try_emplace(name.value, Located<content::Policy>{{}, name.source})
                 .second)
        {
            return Result<void>::failure(
                error(event, "duplicate content_policy '" + name.value + "'", name.source));
        }

        return Result<void>::success();
    }

    const auto found = result.content_policies.find(name.value);
    if (found == result.content_policies.end())
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing policy declaration"});
    }

    auto &policy = found->second.value;
    if (event.stage == Stage::Value)
    {
        auto policy_field_result = policy_field(event, policy);
        if (auto *error = policy_field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }
    else if (event.stage == Stage::Close)
    {
        auto normalized = content::normalize_policy(std::move(policy), [&](const content::Issue &issue) {
            auto location = policy_location(*event.root, issue, event.cursor);
            if (auto *failure = location.error_if())
            {
                return std::move(*failure);
            }

            return error(event, issue.message, *location.value_if());
        });
        if (auto *failure = normalized.error_if())
        {
            return Result<void>::failure(std::move(*failure));
        }

        policy = std::move(*normalized.value_if());
    }

    return Result<void>::success();
}

Result<void> EntryProjection::policy_field(const EntryEvent &event, content::Policy &policy)
{
    const auto &node = *event.node;
    if (node.kind == Kind::RestrictedPaths || node.kind == Kind::AllowedPaths)
    {
        auto &paths = node.kind == Kind::RestrictedPaths ? policy.restricted_paths : policy.allowed_paths;
        for (const auto &path : node.children)
        {
            auto spelling_2_result = spelling(*path.value);
            if (auto *error = spelling_2_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            paths.push_back(std::move(*spelling_2_result.value_if()));
        }

        return Result<void>::success();
    }

    auto spelling_result = spelling(*node.value);
    if (auto *error = spelling_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto literal = std::move(*spelling_result.value_if());
    const auto severity = content::parse_severity(literal);
    if (!severity)
    {
        return Result<void>::failure(error(
            event, "unknown content policy severity '" + literal + "'; expected ignore, report or block",
            node.value->source));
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
        return Result<void>::failure({ErrorCode::InvalidState, "Expected a content policy severity"});
    }

    return Result<void>::success();
}

Result<void> EntryProjection::secret(const EntryEvent &event)
{
    if (event.stage != Stage::Open && event.stage != Stage::Value)
    {
        return Result<void>::success();
    }

    const auto &name = *event.root->name;
    const bool store = event.root->kind == Kind::SecretStore;
    if (event.stage == Stage::Open)
    {
        if (store ? result.secret_stores.contains(name.value) : result.secret_inputs.contains(name.value))
        {
            return Result<void>::failure(
                error(event,
                      std::string(store ? "duplicate secret store '" : "duplicate secret input '") +
                          name.value + "'",
                      name.source));
        }

        return Result<void>::success();
    }

    const auto &value = *event.node->value;
    auto spelling_result = spelling(value);
    if (auto *error = spelling_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto text = std::move(*spelling_result.value_if());
    if (store)
    {
        const auto provider = secret_provider(text);
        if (!provider)
        {
            return Result<void>::failure(error(event, "unsupported secret store provider"));
        }

        result.secret_stores.emplace(name.value, Located<SecretProvider>{*provider, value.source});
    }
    else
    {
        if (text == environment::engine_default_recipe)
        {
            return Result<void>::failure(error(event, "expected an unqualified secret alias", value.source));
        }

        result.secret_inputs.emplace(name.value, Located<std::string>{std::move(text), value.source});
    }

    return Result<void>::success();
}
} // namespace dh::language
