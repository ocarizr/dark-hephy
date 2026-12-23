#pragma once

#include <language/definition_binding.hpp>
#include <syntax/lexer.hpp>
#include <utility>

namespace dh::language
{
class ProfileReader : public syntax::Lexer
{
  public:
    using Lexer::Lexer;
    Result<HostProfile> profile();

  private:
    Result<void> profile_field(HostProfile &result, const std::string &key);
    Result<void> effects(HostProfile &result);
    Result<void> store_grants(HostProfile &result);
    Result<void> read_store(HostProfile &result, const std::string &name);
    Result<void> http_field(HttpGrant &http, const std::string &field);
    Result<void> read_engines();
    bool consume_comma();

    static constexpr auto managed_revision_key = "revision";
    static constexpr auto managed_platform_key = "platform";
    static constexpr auto managed_component_key = "component";
    static constexpr auto managed_version_key = "version";
    static constexpr auto managed_payload_key = "payload";
    static constexpr auto managed_pin_key = "sha256";
    static constexpr auto managed_layout_pin_key = "layoutSha256";
    static constexpr auto managed_arguments_key = "arguments";

    struct ManagedEntry
    {
        unsigned revision = 0;
        std::optional<provisioning::MachineComponent> component;
        std::optional<provisioning::MachinePlatform> platform;
        std::optional<environment::Version> version;
        std::string payload;
        std::string pin;
        std::string layout_pin;
        std::vector<std::string> arguments;
    };

    Result<void> managed_arguments(std::vector<std::string> &arguments);
    Result<void> managed_field(ManagedEntry &entry, bool recipe, const std::string &field);
    Result<void> managed_recipe_field(ManagedEntry &entry, const std::string &field);
    Result<void> managed_entry(provisioning::MachineInstallPolicy &policy, bool recipe,
                               const std::string &name);
    Result<provisioning::MachineInstallPolicy> managed_install_policy();
    static bool valid_payload_pin(std::string_view pin);

    Result<void> preparation_grants(HostProfile &profile);
    Result<provisioning::Grant> read_preparation_grant();
    Result<SecretAccess> read_secret_access();
    Result<ApprovedSecretStore> read_approved_store();
    Result<SecretGrant> read_secret_grant();
    Result<SecretProvider> read_secret_provider();

    template <typename Field, typename Value>
    static Result<void> assign_option(Field &field, Result<Value> parsed)
    {
        if (auto *error = parsed.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        field = std::move(*parsed.value_if());
        return Result<void>::success();
    }

    template <typename ReadValue> Result<void> read_object(ReadValue read)
    {
        auto fields = read_fields(read);
        if (auto *error = fields.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::success();
    }

    template <typename ReadValue> Result<std::set<std::string>> read_fields(ReadValue read)
    {
        std::set<std::string> fields;
        auto expect_3_result = expect("{");
        if (auto *error = expect_3_result.error_if())
        {
            return Result<std::set<std::string>>::failure(std::move(*error));
        }

        if (!remaining().starts_with("}"))
        {
            do
            {
                auto quoted_result = quoted();
                if (auto *error = quoted_result.error_if())
                {
                    return Result<std::set<std::string>>::failure(std::move(*error));
                }

                const auto key = std::move(*quoted_result.value_if());
                if (!fields.insert(key).second)
                {
                    return Result<std::set<std::string>>::failure(fail("duplicate profile field: " + key));
                }

                auto expect_2_result = expect(":");
                if (auto *error = expect_2_result.error_if())
                {
                    return Result<std::set<std::string>>::failure(std::move(*error));
                }

                auto read_result = read(key);
                if (auto *error = read_result.error_if())
                {
                    return Result<std::set<std::string>>::failure(std::move(*error));
                }
            } while (consume_comma());
        }

        auto expect_result = expect("}");
        if (auto *error = expect_result.error_if())
        {
            return Result<std::set<std::string>>::failure(std::move(*error));
        }

        return Result<std::set<std::string>>::success(std::move(fields));
    }
};
} // namespace dh::language
