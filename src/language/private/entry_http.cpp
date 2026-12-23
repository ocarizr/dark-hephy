#include "entry_projection.hpp"

namespace dh::language
{
namespace
{
using Kind = EntryKind;

bool has(const EntryNode &node, Kind kind)
{
    return std::ranges::find(node.children, kind, &EntryNode::kind) != node.children.end();
}
} // namespace

Result<void> EntryProjection::http_field(const EntryEvent &event, HttpStore &http)
{
    const auto &node = *event.node;
    const auto &value = *node.value;
    auto &options = http.options;
    using Options = decltype(http.options);
    constexpr std::pair<Kind, std::string Options::*> fields[]{
        {Kind::Endpoint, &Options::endpoint},
        {Kind::FileField, &Options::file_field},
        {Kind::MetadataField, &Options::metadata_field},
        {Kind::DigestHeader, &Options::digest_header},
        {Kind::SizeHeader, &Options::size_header},
    };
    const auto text = std::ranges::find(fields, node.kind, [](const auto &field) { return field.first; });
    if (text != std::end(fields))
    {
        return assign_field(options.*(text->second), spelling(value));
    }

    switch (node.kind)
    {
    case Kind::Method:
        return assign_field(options.method, http_method(event));
    case Kind::Authorization:
        return assign_field(http.authorization, string(value));
    case Kind::Encoding: {
        auto spelling_2_result = spelling(value);
        if (auto *error = spelling_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (std::move(*spelling_2_result.value_if()) != "json")
        {
            return Result<void>::failure(error(event, "HTTP encoding must be json when specified"));
        }

        options.json = true;
        break;
    }
    case Kind::Header: {
        auto spelling_result = spelling(value);
        if (auto *error = spelling_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto header = std::move(*spelling_result.value_if());
        if (!artifacts::valid_custom_header(node.name->value, header) ||
            !options.headers.emplace(node.name->value, header).second)
        {
            return Result<void>::failure(error(event, "Invalid or duplicate HTTP request header"));
        }

        break;
    }
    case Kind::Property: {
        auto http_property_result = http_property(event, http);
        if (auto *error = http_property_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        break;
    }
    default:
        return Result<void>::failure({ErrorCode::InvalidState, "Expected an HTTP store field"});
    }

    return Result<void>::success();
}

Result<artifacts::HttpMethod> EntryProjection::http_method(const EntryEvent &event)
{
    const auto &value = *event.node->value;
    auto spelling_result = spelling(value);
    if (auto *error = spelling_result.error_if())
    {
        return Result<artifacts::HttpMethod>::failure(std::move(*error));
    }

    const auto method = std::move(*spelling_result.value_if());
    if (method != "post" && method != "put")
    {
        return Result<artifacts::HttpMethod>::failure(
            error(event, "HTTP method must be post or put", value.source));
    }

    return Result<artifacts::HttpMethod>::success(method == "post" ? artifacts::HttpMethod::Post
                                                                   : artifacts::HttpMethod::Put);
}

Result<void> EntryProjection::http_property(const EntryEvent &event, HttpStore &http)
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
        return Result<void>::failure(
            error(event, "Expected a public scalar or variable in HTTP body", value.source));
    }

    if (!http.body.emplace(node.name->value, std::move(property)).second)
    {
        return Result<void>::failure(error(event, "Duplicate HTTP body property"));
    }

    return Result<void>::success();
}

Result<void> EntryProjection::validate_http_store(const EntryEvent &event, const StoreResource &store)
{
    const auto &node = *event.root;
    if (!store.http || !has(node, Kind::Method) ||
        !artifacts::valid_http_endpoint(store.http->options.endpoint) || has(node, Kind::Path) ||
        has(node, Kind::Transfer) || has(node, Kind::Latest) || has(node, Kind::Credential))
    {
        return Result<void>::failure(error(event, "HTTP store requires a literal HTTPS endpoint and method"));
    }

    return Result<void>::success();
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

Result<void> EntryProjection::validate_http(const EntryEvent &event, const HttpStore &http)
{
    if (!valid_http_body_fields(*event.root, http) ||
        !artifacts::valid_http_field(http.options.digest_header) ||
        !artifacts::valid_http_field(http.options.size_header))
    {
        return Result<void>::failure(error(event, "Invalid HTTP body fields or response header contract"));
    }

    return Result<void>::success();
}

} // namespace dh::language
