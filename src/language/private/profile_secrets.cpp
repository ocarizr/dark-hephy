#include "profile_reader.hpp"
#include "types.hpp"
#include <algorithm>

namespace dh::language
{
Result<SecretProvider> ProfileReader::read_secret_provider()
{
    auto name = quoted();
    if (auto *error = name.error_if())
    {
        return Result<SecretProvider>::failure(std::move(*error));
    }

    if (const auto provider = secret_provider(*name.value_if()))
    {
        return Result<SecretProvider>::success(*provider);
    }

    return Result<SecretProvider>::failure(fail("unsupported secret store provider"));
}

Result<SecretGrant> ProfileReader::read_secret_grant()
{
    SecretGrant grant;
    constexpr std::pair<std::string_view, std::string SecretGrant::*> fields[]{
        {"definition", &SecretGrant::definition},
        {"workflow", &SecretGrant::workflow},
        {"step", &SecretGrant::step},
        {"scope", &SecretGrant::scope},
        {"identifier", &SecretGrant::identifier},
        {"version", &SecretGrant::version},
        {"identity", &SecretGrant::identity},
        {"consumer", &SecretGrant::consumer},
    };
    auto json_object_result = read_object([&](const std::string &key) -> Result<void> {
        const auto field = std::ranges::find(fields, key, [](const auto &entry) { return entry.first; });
        if (field == std::end(fields))
        {
            return Result<void>::failure(fail("unknown secret grant field"));
        }

        auto quoted_result = quoted();
        if (auto *error = quoted_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        grant.*(field->second) = std::move(*quoted_result.value_if());

        return Result<void>::success();
    });
    if (auto *error = json_object_result.error_if())
    {
        return Result<SecretGrant>::failure(std::move(*error));
    }

    if (grant.definition.empty() || grant.workflow.empty() || grant.step.empty() || grant.scope.empty() ||
        grant.identifier.empty() || grant.version.empty() || grant.consumer.empty())
    {
        return Result<SecretGrant>::failure(fail("incomplete operator secret grant"));
    }

    return Result<SecretGrant>::success(std::move(grant));
}

Result<ApprovedSecretStore> ProfileReader::read_approved_store()
{
    ApprovedSecretStore store;
    auto fields = read_fields([&](const std::string &key) {
        if (key == "provider")
        {
            return assign_option(store.provider, read_secret_provider());
        }

        if (key == "grants")
        {
            return read_object([&](const std::string &name) {
                auto grant = read_secret_grant();
                if (auto *error = grant.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }

                store.grants.emplace(name, std::move(*grant.value_if()));
                return Result<void>::success();
            });
        }

        return Result<void>::failure(fail("unknown secret access store field"));
    });
    if (auto *error = fields.error_if())
    {
        return Result<ApprovedSecretStore>::failure(std::move(*error));
    }

    if (!fields.value_if()->contains("provider") || !fields.value_if()->contains("grants"))
    {
        return Result<ApprovedSecretStore>::failure(
            fail("operator secret store requires provider and grants"));
    }

    return Result<ApprovedSecretStore>::success(std::move(store));
}

Result<SecretAccess> ProfileReader::read_secret_access()
{
    SecretAccess access;
    auto fields = read_object([&](const std::string &field) {
        if (field == "python")
        {
            return assign_option(access.python, quoted());
        }

        if (field == "worker")
        {
            return assign_option(access.worker, quoted());
        }

        if (field == "stores")
        {
            return read_object([&](const std::string &alias) {
                auto store = read_approved_store();
                if (auto *error = store.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }

                access.stores.emplace(alias, std::move(*store.value_if()));
                return Result<void>::success();
            });
        }

        return Result<void>::failure(fail("unknown secret access field"));
    });
    if (auto *error = fields.error_if())
    {
        return Result<SecretAccess>::failure(std::move(*error));
    }

    if (access.python.empty() || access.worker.empty())
    {
        return Result<SecretAccess>::failure(fail("secret access requires operator Python and worker paths"));
    }

    return Result<SecretAccess>::success(std::move(access));
}
} // namespace dh::language
