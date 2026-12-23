#include "profile_reader.hpp"
#include <algorithm>

namespace dh::language
{
Result<HostProfile> ProfileReader::profile()
{
    HostProfile result;
    auto fields = read_fields([&](const std::string &key) { return profile_field(result, key); });
    if (auto *error = fields.error_if())
    {
        return Result<HostProfile>::failure(std::move(*error));
    }

    if (!fields.value_if()->contains("schema") || !remaining().empty())
    {
        return Result<HostProfile>::failure(fail("expected a complete schema 1 operator profile"));
    }

    return Result<HostProfile>::success(std::move(result));
}

Result<void> ProfileReader::profile_field(HostProfile &result, const std::string &key)
{
    if (key == "schema")
    {
        return expect("1");
    }

    if (key == "effects")
    {
        return effects(result);
    }

    if (key == "stores")
    {
        return store_grants(result);
    }

    if (key == "secretAccess")
    {
        return assign_option(result.secrets, read_secret_access());
    }

    if (key == "prepare")
    {
        return preparation_grants(result);
    }

    if (key == "managedInstall")
    {
        return assign_option(result.machine_install, managed_install_policy());
    }

    if (key == "source")
    {
        auto source = quoted();
        if (auto *error = source.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::success();
    }

    if (key == "engines")
    {
        return read_engines();
    }

    return Result<void>::failure(fail("unknown profile field: " + key));
}

Result<void> ProfileReader::read_engines()
{
    return read_object([&](const std::string &) {
        return read_object([&](const std::string &field) {
            if (field != "root")
            {
                return Result<void>::failure(fail("unknown profile engine field: " + field));
            }

            auto root = quoted();
            if (auto *error = root.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            return Result<void>::success();
        });
    });
}

Result<void> ProfileReader::effects(HostProfile &result)
{
    auto expect_2_result = expect("[");
    if (auto *error = expect_2_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!remaining().starts_with("]"))
    {
        do
        {
            auto quoted_result = quoted();
            if (auto *error = quoted_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            if (!result.effects.insert(std::move(*quoted_result.value_if())).second)
            {
                return Result<void>::failure(fail("duplicate profile effect"));
            }
        } while (consume_comma());
    }

    auto expect_result = expect("]");
    if (auto *error = expect_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::success();
}

Result<void> ProfileReader::store_grants(HostProfile &result)
{
    return read_object([&](const std::string &name) { return read_store(result, name); });
}

Result<void> ProfileReader::read_store(HostProfile &result, const std::string &name)
{
    std::string root;
    HttpGrant http;
    bool http_fields = false;
    auto read = read_object([&](const std::string &field) -> Result<void> {
        if (field == "allowedRoot")
        {
            return assign_option(root, quoted());
        }

        if (field == "credential")
        {
            auto credential = quoted();
            if (auto *error = credential.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            auto &alias = *credential.value_if();
            if (!syntax::valid_identifier(alias))
            {
                return Result<void>::failure(fail("invalid profile store credential alias"));
            }

            result.smb_credentials.emplace(name, std::move(alias));
            return Result<void>::success();
        }

        http_fields = true;
        return http_field(http, field);
    });
    if (!read)
    {
        return read;
    }

    if (http_fields)
    {
        if (!root.empty() || result.smb_credentials.contains(name) ||
            !artifacts::valid_http_endpoint(http.endpoint) ||
            (http.method != "post" && http.method != "put") ||
            (!http.authorization.empty() && !syntax::valid_identifier(http.authorization)))
        {
            return Result<void>::failure(fail("Invalid HTTP publication grant"));
        }

        result.http_stores.emplace(name, std::move(http));
        return Result<void>::success();
    }

    if (root.empty())
    {
        return Result<void>::failure(fail("profile store requires an allowedRoot"));
    }

    result.allowed_roots.emplace(name, std::move(root));
    return Result<void>::success();
}

Result<void> ProfileReader::http_field(HttpGrant &http, const std::string &field)
{
    constexpr std::pair<std::string_view, std::string HttpGrant::*> strings[]{
        {"endpoint", &HttpGrant::endpoint},
        {"method", &HttpGrant::method},
        {"authorization", &HttpGrant::authorization},
        {"receiptRoot", &HttpGrant::receipt_root},
    };
    const auto text = std::ranges::find(strings, field, [](const auto &entry) { return entry.first; });
    if (text != std::end(strings))
    {
        return assign_option(http.*(text->second), quoted());
    }

    if (field == "idempotency")
    {
        auto enabled = boolean_value();
        if (auto *error = enabled.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        http.idempotency = enabled.value_if()->value;
        return Result<void>::success();
    }

    if (field == "headers")
    {
        return read_object([&](const std::string &header) {
            auto quoted_result = quoted();
            if (auto *error = quoted_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            auto &value = *quoted_result.value_if();
            if (!artifacts::valid_custom_header(header, value))
            {
                return Result<void>::failure(fail("Invalid HTTP header grant"));
            }

            http.headers.emplace(header, std::move(value));
            return Result<void>::success();
        });
    }

    return Result<void>::failure(fail("unknown profile store field: " + field));
}

bool ProfileReader::consume_comma()
{
    if (!remaining().starts_with(","))
    {
        return false;
    }

    ++offset;
    return true;
}
} // namespace dh::language

namespace dh
{
Result<HostProfile> parse_host_profile(std::string_view text)
{
    return language::ProfileReader(text, false).profile();
}
} // namespace dh
