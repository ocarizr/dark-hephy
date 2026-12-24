#pragma once
#include <functional>
#include <language/definition.hpp>
#include <provisioning/dependency_specs.hpp>
#include <result/result.hpp>
#include <set>
#include <string_view>

namespace dh
{
struct SecretGrant
{
    std::string definition;
    std::string workflow;
    std::string step;
    std::string scope;
    std::string identifier;
    std::string version;
    std::string identity;
    std::string consumer;
    bool operator==(const SecretGrant &) const = default;
};

struct ApprovedSecretStore
{
    SecretProvider provider{};
    std::map<std::string, SecretGrant, std::less<>> grants;
};

struct SecretAccess
{
    std::string python;
    std::string worker;
    std::map<std::string, ApprovedSecretStore, std::less<>> stores;
};

struct HttpGrant
{
    std::string endpoint;
    std::string method;
    std::string authorization;
    std::string receipt_root;
    artifacts::HttpHeaders headers;
    bool idempotency = false;
    bool operator==(const HttpGrant &) const = default;
};

struct HostProfile
{
    std::set<std::string, std::less<>> effects;
    std::map<std::string, std::string, std::less<>> allowed_roots;
    std::map<std::string, std::string, std::less<>> smb_credentials{};
    std::map<std::string, HttpGrant, std::less<>> http_stores{};
    provisioning::Grants preparation;
    std::optional<SecretAccess> secrets;
    provisioning::MachineInstallPolicy machine_install;
};

Result<HostProfile> parse_host_profile(std::string_view text);

struct Inputs
{
    std::map<std::string, std::string, std::less<>> explicit_values{};
    std::function<Result<std::optional<std::string>>(std::string_view)> environment{};
    bool structural = false;
};

Result<void> add_input(decltype(Inputs::explicit_values) &inputs, std::string_view assignment);
Result<Definition> parse(std::string_view text, const std::filesystem::path &entry_file = {},
                         const Inputs &inputs = {});
} // namespace dh
