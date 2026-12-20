#include "darkhephy/environment/environment.hpp"
#include "darkhephy/language/language.hpp"
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "language_types.hpp"
#include <algorithm>
#include <charconv>
#include <darkhephy/syntax/grammar.hpp>
#include <utility>

namespace dh
{
namespace
{
using syntax::valid_identifier;
constexpr std::string_view provider_field = "provider";

class ProfileReader : public syntax::Lexer
{
  public:
    using Lexer::Lexer;

    HostProfile profile()
    {
        HostProfile result;
        const auto fields = json_object([&](const std::string &key) {
            if (key == "schema")
            {
                expect("1");
            }
            else if (key == "effects")
            {
                effects(result);
            }
            else if (key == "stores")
            {
                store_grants(result);
            }
            else if (key == "secretAccess")
            {
                result.secrets = read_secret_access();
            }
            else if (key == "prepare")
            {
                preparation_grants(result);
            }
            else if (key == "managedInstall")
            {
                result.machine_install = managed_install_policy();
            }
            else if (key == "source")
            {
                quoted();
            }
            else if (key == "engines")
            {
                json_object([&](const std::string &) {
                    json_object([&](const std::string &field) {
                        if (field != "root")
                        {
                            fail("unknown profile engine field: " + field);
                        }

                        quoted();
                    });
                });
            }
            else
            {
                fail("unknown profile field: " + key);
            }
        });
        if (!fields.contains("schema") || !remaining().empty())
        {
            fail("expected a complete schema 1 operator profile");
        }

        return result;
    }

  private:
    void effects(HostProfile &result)
    {
        expect("[");
        if (!remaining().starts_with("]"))
        {
            do
            {
                if (!result.effects.insert(quoted()).second)
                {
                    fail("duplicate profile effect");
                }
            } while (consume_comma());
        }

        expect("]");
    }

    void store_grants(HostProfile &result)
    {
        json_object([&](const std::string &name) {
            std::string root;
            HttpGrant http;
            bool http_fields = false;
            json_object([&](const std::string &field) {
                if (field == "allowedRoot")
                {
                    root = quoted();
                }
                else if (field == "credential")
                {
                    auto alias = quoted();
                    if (!valid_identifier(alias))
                    {
                        fail("invalid profile store credential alias");
                    }

                    result.smb_credentials.emplace(name, std::move(alias));
                }
                else
                {
                    http_fields = true;
                    if (field == "endpoint")
                    {
                        http.endpoint = quoted();
                    }
                    else if (field == "method")
                    {
                        http.method = quoted();
                    }
                    else if (field == "authorization")
                    {
                        http.authorization = quoted();
                    }
                    else if (field == "receiptRoot")
                    {
                        http.receipt_root = quoted();
                    }
                    else if (field == "idempotency")
                    {
                        http.idempotency = boolean_value().value;
                    }
                    else if (field == "headers")
                    {
                        json_object([&](const std::string &header) {
                            auto value = quoted();
                            if (!artifacts::valid_custom_header(header, value))
                            {
                                fail("Invalid HTTP header grant");
                            }

                            http.headers.emplace(header, std::move(value));
                        });
                    }
                    else
                    {
                        fail("unknown profile store field: " + field);
                    }
                }
            });
            if (http_fields)
            {
                if (!root.empty() || result.smb_credentials.contains(name) ||
                    !artifacts::valid_http_endpoint(http.endpoint) ||
                    (http.method != "post" && http.method != "put") ||
                    (!http.authorization.empty() && !valid_identifier(http.authorization)))
                {
                    fail("Invalid HTTP publication grant");
                }

                result.http_stores.emplace(name, std::move(http));
                return;
            }

            if (root.empty())
            {
                fail("profile store requires an allowedRoot");
            }

            result.allowed_roots.emplace(name, std::move(root));
        });
    }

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

    void managed_arguments(std::vector<std::string> &arguments)
    {
        expect("[");
        do
        {
            arguments.push_back(quoted());
            if (arguments.back().empty() || arguments.back().find('\0') != std::string::npos)
            {
                fail("managed install arguments must be nonempty strings without NUL");
            }
        } while (consume_comma());

        expect("]");
    }

    void managed_field(ManagedEntry &entry, bool recipe, const std::string &field)
    {
        using namespace provisioning;
        if (field == managed_revision_key)
        {
            const auto value = quoted();
            const auto end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, entry.revision);
            if (parsed.ec != std::errc{} || parsed.ptr != end || entry.revision == 0)
            {
                fail("managed install revision must be a positive integer string");
            }
        }
        else if (field == managed_platform_key)
        {
            const auto value = quoted();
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
            const auto value = quoted();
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
            managed_recipe_field(entry, field);
        }
        else
        {
            fail("unknown managed install recipe or grant field: " + field);
        }
    }

    void managed_recipe_field(ManagedEntry &entry, const std::string &field)
    {
        if (field == managed_version_key)
        {
            entry.version = environment::parse_version(quoted());
        }
        else if (field == managed_payload_key)
        {
            entry.payload = quoted();
        }
        else if (field == managed_pin_key)
        {
            entry.pin = quoted();
        }
        else if (field == managed_layout_pin_key)
        {
            entry.layout_pin = quoted();
            if (!valid_payload_pin(entry.layout_pin))
            {
                fail("managed install layoutSha256 requires a lowercase SHA-256 pin");
            }
        }
        else if (field == managed_arguments_key)
        {
            managed_arguments(entry.arguments);
        }
        else
        {
            fail("unknown managed install recipe or grant field: " + field);
        }
    }

    void managed_entry(provisioning::MachineInstallPolicy &policy, bool recipe, const std::string &name)
    {
        using namespace provisioning;
        if (name.empty() ||
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") !=
                std::string::npos)
        {
            fail("managed install recipe names require letters, digits, underscores or hyphens");
        }

        ManagedEntry entry;
        json_object([&](const std::string &field) { managed_field(entry, recipe, field); });
        if (entry.revision == 0 || !entry.platform || !entry.component)
        {
            fail("managed install requires a revision, supported platform name and machine component");
        }

        const MachineInstallScope scope{entry.revision, *entry.platform, *entry.component};
        if (recipe)
        {
            if (!entry.version || entry.payload.empty() || entry.payload.find('\0') != std::string::npos ||
                !valid_payload_pin(entry.pin) || entry.arguments.empty())
            {
                fail("managed install recipe requires a numeric version, payload, lowercase SHA-256 "
                     "pin "
                     "and unattended arguments");
            }

            policy.recipes.emplace(name,
                                   MachineInstallRecipe{scope,
                                                        *entry.version,
                                                        {from_utf8(entry.payload), std::move(entry.pin)},
                                                        std::move(entry.arguments),
                                                        std::move(entry.layout_pin)});
        }
        else
        {
            policy.grants.emplace(name, scope);
        }
    }

    provisioning::MachineInstallPolicy managed_install_policy()
    {
        provisioning::MachineInstallPolicy policy;
        json_object([&](const std::string &section) {
            const bool recipe = section == "recipes";
            if (!recipe && section != "grants")
            {
                fail("unknown managedInstall field: " + section);
            }

            json_object([&](const std::string &name) { managed_entry(policy, recipe, name); });
        });
        return policy;
    }

    static bool valid_payload_pin(std::string_view pin)
    {
        constexpr auto sha256_digits = 64;
        constexpr std::string_view lower_hex = "0123456789abcdef";
        return pin.size() == sha256_digits && pin.find_first_not_of(lower_hex) == std::string_view::npos;
    }

    void preparation_grants(HostProfile &profile)
    {
        using environment::RequirementKind;
        json_object([&](const std::string &key) {
            const auto kind = key == environment::kind_name(RequirementKind::tool) ? RequirementKind::tool
                              : key == environment::kind_name(RequirementKind::sdk)
                                  ? RequirementKind::sdk
                                  : RequirementKind::runtime;
            if (kind == RequirementKind::runtime)
            {
                fail("unknown profile preparation kind: " + key);
            }

            json_object([&](const std::string &name) {
                using namespace provisioning;
                std::optional<environment::Version> version;
                std::string source_root, provider, payload, sha256;
                const auto fields = json_object([&](const std::string &field) {
                    if (field == "version")
                    {
                        version = environment::parse_version(quoted());
                        if (!version)
                        {
                            fail("preparation grant requires a numeric version");
                        }
                    }
                    else if (field == "sourceRoot")
                    {
                        source_root = quoted();
                    }
                    else if (field == "provider")
                    {
                        provider = quoted();
                    }
                    else if (field == "payload")
                    {
                        payload = quoted();
                    }
                    else if (field == "sha256")
                    {
                        sha256 = quoted();
                    }
                    else
                    {
                        fail("unknown profile preparation field: " + field);
                    }
                });
                if (!version)
                {
                    fail("preparation grant requires a version");
                }

                const environment::RequirementId id{kind, name};
                if (fields.contains("sourceRoot"))
                {
                    if (fields.size() != 2 || source_root.empty())
                    {
                        fail("a staged grant requires only version and sourceRoot");
                    }

                    profile.preparation.emplace(id, Grant{*version, StagedDirectory{from_utf8(source_root)}});
                }
                else
                {
                    if (payload.empty() || !valid_payload_pin(sha256))
                    {
                        fail("a provider grant requires a payload and a lowercase SHA-256 pin");
                    }

                    if (provider == "archive")
                    {
                        profile.preparation.emplace(
                            id, Grant{*version, ManagedArchive{from_utf8(payload), sha256}});
                    }
                    else if (provider == "installer")
                    {
                        profile.preparation.emplace(
                            id, Grant{*version, UnattendedInstaller{from_utf8(payload), sha256}});
                    }
                    else
                    {
                        fail("unknown preparation provider: " + provider);
                    }
                }
            });
        });
    }

    SecretProvider read_secret_provider(std::string_view name)
    {
        if (const auto provider = language::secret_provider(name))
        {
            return *provider;
        }

        fail("unsupported secret store provider");
    }

    SecretGrant read_secret_grant()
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
        json_object([&](const std::string &key) {
            const auto field = std::ranges::find(fields, key, [](const auto &entry) { return entry.first; });
            if (field == std::end(fields))
            {
                fail("unknown secret grant field");
            }

            grant.*(field->second) = quoted();
        });
        if (grant.definition.empty() || grant.workflow.empty() || grant.step.empty() || grant.scope.empty() ||
            grant.identifier.empty() || grant.version.empty() || grant.consumer.empty())
        {
            fail("incomplete operator secret grant");
        }

        return grant;
    }

    SecretAccess read_secret_access()
    {
        SecretAccess access;
        json_object([&](const std::string &field) {
            if (field == "python")
            {
                access.python = quoted();
            }
            else if (field == "worker")
            {
                access.worker = quoted();
            }
            else if (field == "stores")
            {
                json_object([&](const std::string &alias) {
                    ApprovedSecretStore store;
                    const auto fields = json_object([&](const std::string &key) {
                        if (key == provider_field)
                        {
                            store.provider = read_secret_provider(quoted());
                        }
                        else if (key == "grants")
                        {
                            json_object([&](const std::string &name) {
                                store.grants.emplace(name, read_secret_grant());
                            });
                        }
                        else
                        {
                            fail("unknown secret access store field");
                        }
                    });
                    if (!fields.contains(std::string(provider_field)) || !fields.contains("grants"))
                    {
                        fail("operator secret store requires provider and grants");
                    }

                    access.stores.emplace(alias, std::move(store));
                });
            }
            else
            {
                fail("unknown secret access field");
            }
        });
        if (access.python.empty() || access.worker.empty())
        {
            fail("secret access requires operator Python and worker paths");
        }

        return access;
    }

    bool consume_comma()
    {
        if (!remaining().starts_with(","))
        {
            return false;
        }

        expect(",");
        return true;
    }

    template <typename ReadValue> std::set<std::string> json_object(ReadValue read)
    {
        std::set<std::string> fields;
        expect("{");
        if (!remaining().starts_with("}"))
        {
            do
            {
                const auto key = quoted();
                if (!fields.insert(key).second)
                {
                    fail("duplicate profile field: " + key);
                }

                expect(":");
                read(key);
            } while (consume_comma());
        }

        expect("}");
        return fields;
    }
};
} // namespace

HostProfile parse_host_profile(std::string_view text)
{
    return ProfileReader(text, false).profile();
}
} // namespace dh
