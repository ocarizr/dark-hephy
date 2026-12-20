#include "darkhephy/perforce/perforce_source.hpp"
#include "perforce_binding.hpp"

namespace dh::source_control
{
using namespace detail;

bool perforce_selected(const fs::path &path, bool git_detected, bool permit_external_git)
{
    const auto binding = setting(source_binding);
    if (!binding.empty() && binding != "perforce" && binding != "git" && binding != "directory")
    {
        throw std::runtime_error("DARKHEPHY_SOURCE must select perforce, git or directory");
    }

    const auto mapped = in_workspace(path);
    if (binding.empty() && mapped && git_detected)
    {
        throw std::runtime_error("Both Git and Perforce were detected. Set the operator source binding");
    }

    return binding == "perforce" ? mapped || !git_detected || !permit_external_git
                                 : binding.empty() && mapped;
}

} // namespace dh::source_control
