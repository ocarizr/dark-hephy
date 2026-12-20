#include "darkhephy/artifacts/artifact_products.hpp"
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include <algorithm>
#include <stdexcept>

namespace dh::artifacts
{
std::string project_stem(std::string_view project)
{
    return path_utf8(from_utf8(project).stem());
}

std::string default_logical_name(const ProductDescriptor &product, const Origin &origin)
{
    if (!origin.project || !origin.build)
    {
        throw std::invalid_argument("Default artifact name requires a project and resolved build");
    }

    const auto &identity = *origin.build;
    auto base = identity.target ? *identity.target : project_stem(*origin.project);
    const auto suffix = std::holds_alternative<EditorBundle>(product)
                            ? build::role_label(build::BuildRole::Editor)
                            : build::role_label(identity.role);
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

    return base + "-" + std::string(build::native_platform_name(identity.platform)) + "-" +
           std::string(build::configuration_label(identity.configuration));
}

} // namespace dh::artifacts
