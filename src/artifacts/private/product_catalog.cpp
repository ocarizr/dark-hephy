#include <algorithm>
#include <artifacts/models/products.hpp>
#include <platform_contracts/paths.hpp>

namespace dh::artifacts
{
Result<std::string> project_stem(std::string_view project)
{
    auto path = platform::path_from_utf8(project);
    if (auto *error = path.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return platform::path_to_utf8(path.value_if()->stem());
}

Result<std::string> default_logical_name(const ProductDescriptor &product, const Origin &origin)
{
    if (!origin.project || !origin.build)
    {
        return Result<std::string>::failure(
            {ErrorCode::InvalidInput, "Default artifact name requires a project and resolved build"});
    }

    const auto &identity = *origin.build;
    auto stem =
        identity.target ? Result<std::string>::success(*identity.target) : project_stem(*origin.project);
    if (auto *error = stem.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto base = std::move(*stem.value_if());
    auto label = build::role_label(std::holds_alternative<EditorBundle>(product) ? build::BuildRole::Editor
                                                                                 : identity.role);
    if (auto *error = label.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto suffix = *label.value_if();
    if (!identity.target && identity.role != build::BuildRole::Game)
    {
        const auto fold = [](char c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; };
        if (base.size() < suffix.size() ||
            !std::ranges::equal(std::string_view(base).substr(base.size() - suffix.size()), suffix, {}, fold,
                                fold))
        {
            base += suffix;
        }
    }

    auto platform = build::native_platform_name(identity.platform);
    if (auto *error = platform.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto configuration = build::configuration_label(identity.configuration);
    if (auto *error = configuration.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return Result<std::string>::success(base + "-" + std::string(*platform.value_if()) + "-" +
                                        std::string(*configuration.value_if()));
}
} // namespace dh::artifacts
