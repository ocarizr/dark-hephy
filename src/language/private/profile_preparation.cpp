#include "profile_reader.hpp"
#include "source_path.hpp"
#include <algorithm>
#include <charconv>
#include <environment/requirements_and_recipes.hpp>

namespace dh::language
{
Result<void> ProfileReader::managed_arguments(std::vector<std::string> &arguments)
{
    auto expect_2_result = expect("[");
    if (auto *error = expect_2_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    do
    {
        auto quoted_result = quoted();
        if (auto *error = quoted_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        arguments.push_back(std::move(*quoted_result.value_if()));
        if (arguments.back().empty() || arguments.back().find('\0') != std::string::npos)
        {
            return Result<void>::failure(
                fail("managed install arguments must be nonempty strings without NUL"));
        }
    } while (consume_comma());

    auto expect_result = expect("]");
    if (auto *error = expect_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> ProfileReader::managed_field(ManagedEntry &entry, bool recipe, const std::string &field)
{
    using namespace provisioning;
    if (field == managed_revision_key)
    {
        auto quoted_3_result = quoted();
        if (auto *error = quoted_3_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto value = std::move(*quoted_3_result.value_if());
        const auto end = value.data() + value.size();
        const auto parsed = std::from_chars(value.data(), end, entry.revision);
        if (parsed.ec != std::errc{} || parsed.ptr != end || entry.revision == 0)
        {
            return Result<void>::failure(fail("managed install revision must be a positive integer string"));
        }
    }
    else if (field == managed_platform_key)
    {
        auto quoted_2_result = quoted();
        if (auto *error = quoted_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto value = std::move(*quoted_2_result.value_if());
        for (const auto candidate : machine_platforms)
        {
            if (value == platform_name(candidate))
            {
                entry.platform = candidate;
            }
        }
    }
    else if (field == managed_component_key)
    {
        auto quoted_result = quoted();
        if (auto *error = quoted_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto value = std::move(*quoted_result.value_if());
        for (const auto candidate : machine_components)
        {
            if (value == component_name(candidate))
            {
                entry.component = candidate;
            }
        }
    }
    else if (recipe)
    {
        auto managed_recipe_field_result = managed_recipe_field(entry, field);
        if (auto *error = managed_recipe_field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }
    else
    {
        return Result<void>::failure(fail("unknown managed install recipe or grant field: " + field));
    }

    return Result<void>::success();
}

Result<void> ProfileReader::managed_recipe_field(ManagedEntry &entry, const std::string &field)
{
    if (field == managed_version_key)
    {
        auto quoted_4_result = quoted();
        if (auto *error = quoted_4_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        entry.version = environment::parse_version(std::move(*quoted_4_result.value_if()));
    }
    else if (field == managed_payload_key)
    {
        auto quoted_3_result = quoted();
        if (auto *error = quoted_3_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        entry.payload = std::move(*quoted_3_result.value_if());
    }
    else if (field == managed_pin_key)
    {
        auto quoted_2_result = quoted();
        if (auto *error = quoted_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        entry.pin = std::move(*quoted_2_result.value_if());
    }
    else if (field == managed_layout_pin_key)
    {
        auto quoted_result = quoted();
        if (auto *error = quoted_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        entry.layout_pin = std::move(*quoted_result.value_if());
        if (!valid_payload_pin(entry.layout_pin))
        {
            return Result<void>::failure(
                fail("managed install layoutSha256 requires a lowercase SHA-256 pin"));
        }
    }
    else if (field == managed_arguments_key)
    {
        auto managed_arguments_result = managed_arguments(entry.arguments);
        if (auto *error = managed_arguments_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }
    else
    {
        return Result<void>::failure(fail("unknown managed install recipe or grant field: " + field));
    }

    return Result<void>::success();
}

Result<void> ProfileReader::managed_entry(provisioning::MachineInstallPolicy &policy, bool recipe,
                                          const std::string &name)
{
    using namespace provisioning;
    if (name.empty() ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") !=
            std::string::npos)
    {
        return Result<void>::failure(
            fail("managed install recipe names require letters, digits, underscores or hyphens"));
    }

    ManagedEntry entry;
    auto json_object_result = read_object([&](const std::string &field) -> Result<void> {
        auto managed_field_result = managed_field(entry, recipe, field);
        if (auto *error = managed_field_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::success();
    });
    if (auto *error = json_object_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (entry.revision == 0 || !entry.platform || !entry.component)
    {
        return Result<void>::failure(
            fail("managed install requires a revision, supported platform name and machine component"));
    }

    const MachineInstallScope scope{entry.revision, *entry.platform, *entry.component};
    if (recipe)
    {
        if (!entry.version || entry.payload.empty() || entry.payload.find('\0') != std::string::npos ||
            !valid_payload_pin(entry.pin) || entry.arguments.empty())
        {
            return Result<void>::failure(
                fail("managed install recipe requires a numeric version, payload, lowercase SHA-256 "
                     "pin "
                     "and unattended arguments"));
        }

        auto payload = source_path(entry.payload);
        if (auto *error = payload.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        policy.recipes.emplace(name,
                               MachineInstallRecipe{scope,
                                                    *entry.version,
                                                    {std::move(*payload.value_if()), std::move(entry.pin)},
                                                    std::move(entry.arguments),
                                                    std::move(entry.layout_pin)});
    }
    else
    {
        policy.grants.emplace(name, scope);
    }

    return Result<void>::success();
}

Result<provisioning::MachineInstallPolicy> ProfileReader::managed_install_policy()
{
    provisioning::MachineInstallPolicy policy;
    auto json_object_result = read_object([&](const std::string &section) -> Result<void> {
        const bool recipe = section == "recipes";
        if (!recipe && section != "grants")
        {
            return Result<void>::failure(fail("unknown managedInstall field: " + section));
        }

        auto json_object_result = read_object([&](const std::string &name) -> Result<void> {
            auto managed_entry_result = managed_entry(policy, recipe, name);
            if (auto *error = managed_entry_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            return Result<void>::success();
        });
        if (auto *error = json_object_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::success();
    });
    if (auto *error = json_object_result.error_if())
    {
        return Result<provisioning::MachineInstallPolicy>::failure(std::move(*error));
    }

    return Result<provisioning::MachineInstallPolicy>::success(std::move(policy));
}

bool ProfileReader::valid_payload_pin(std::string_view pin)
{
    constexpr auto sha256_digits = 64;
    constexpr std::string_view lower_hex = "0123456789abcdef";
    return pin.size() == sha256_digits && pin.find_first_not_of(lower_hex) == std::string_view::npos;
}

Result<void> ProfileReader::preparation_grants(HostProfile &profile)
{
    using environment::RequirementKind;
    return read_object([&](const std::string &key) {
        const auto kind = key == environment::kind_name(RequirementKind::tool)  ? RequirementKind::tool
                          : key == environment::kind_name(RequirementKind::sdk) ? RequirementKind::sdk
                                                                                : RequirementKind::runtime;
        if (kind == RequirementKind::runtime)
        {
            return Result<void>::failure(fail("unknown profile preparation kind: " + key));
        }

        return read_object([&](const std::string &name) {
            auto grant = read_preparation_grant();
            if (auto *error = grant.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            profile.preparation.emplace(environment::RequirementId{kind, name}, std::move(*grant.value_if()));
            return Result<void>::success();
        });
    });
}

Result<provisioning::Grant> ProfileReader::read_preparation_grant()
{
    using namespace provisioning;

    struct GrantFields
    {
        std::string source_root;
        std::string provider;
        std::string payload;
        std::string sha256;
    };

    GrantFields text;
    std::optional<environment::Version> version;
    auto fields = read_fields([&](const std::string &field) {
        if (field == "version")
        {
            auto input = quoted();
            if (auto *error = input.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            version = environment::parse_version(*input.value_if());
            if (!version)
            {
                return Result<void>::failure(fail("preparation grant requires a numeric version"));
            }

            return Result<void>::success();
        }

        constexpr std::pair<std::string_view, std::string GrantFields::*> strings[]{
            {"sourceRoot", &GrantFields::source_root},
            {"provider", &GrantFields::provider},
            {"payload", &GrantFields::payload},
            {"sha256", &GrantFields::sha256},
        };
        const auto found = std::ranges::find(strings, field, [](const auto &entry) { return entry.first; });
        if (found == std::end(strings))
        {
            return Result<void>::failure(fail("unknown profile preparation field: " + field));
        }

        return assign_option(text.*(found->second), quoted());
    });
    if (auto *error = fields.error_if())
    {
        return Result<Grant>::failure(std::move(*error));
    }

    if (!version)
    {
        return Result<Grant>::failure(fail("preparation grant requires a version"));
    }

    if (fields.value_if()->contains("sourceRoot"))
    {
        if (fields.value_if()->size() != 2 || text.source_root.empty())
        {
            return Result<Grant>::failure(fail("a staged grant requires only version and sourceRoot"));
        }

        auto path = source_path(text.source_root);
        if (auto *error = path.error_if())
        {
            return Result<Grant>::failure(std::move(*error));
        }

        return Result<Grant>::success(Grant{*version, StagedDirectory{std::move(*path.value_if())}});
    }

    if (text.payload.empty() || !valid_payload_pin(text.sha256))
    {
        return Result<Grant>::failure(
            fail("a provider grant requires a payload and a lowercase SHA-256 pin"));
    }

    const bool archive = text.provider == "archive";
    if (!archive && text.provider != "installer")
    {
        return Result<Grant>::failure(fail("unknown preparation provider: " + text.provider));
    }

    auto path = source_path(text.payload);
    if (auto *error = path.error_if())
    {
        return Result<Grant>::failure(std::move(*error));
    }

    auto &payload = *path.value_if();
    if (archive)
    {
        return Result<Grant>::success(
            Grant{*version, ManagedArchive{std::move(payload), std::move(text.sha256)}});
    }

    return Result<Grant>::success(
        Grant{*version, UnattendedInstaller{std::move(payload), std::move(text.sha256)}});
}
} // namespace dh::language
