#include "unreal_detail.hpp"
#include <charconv>
#include <fstream>

namespace fs = std::filesystem;

namespace dh::unreal_detail
{
engine::CompletedOperation read_smoke_evidence(int exit_code, const fs::path &output)
{
    const auto report = output / "index.json";
    const auto log = output / "automation.log";
    if (exit_code != 0 || !fs::is_regular_file(report))
    {
        return {exit_code};
    }

    std::ifstream evidence(log);
    constexpr std::string_view marker = "LogAutomationCommandLine: Display: Running ";
    std::string line;
    while (std::getline(evidence, line))
    {
        auto start = line.find(marker);
        if (start != std::string::npos)
        {
            unsigned count = 0;
            auto result =
                std::from_chars(line.data() + start + marker.size(), line.data() + line.size(), count);
            if (result.ec == std::errc{} && count > 0 &&
                std::string_view(result.ptr).starts_with(" Automation Tests"))
            {
                return {exit_code, engine::SmokeEvidence{report, log, count}};
            }
        }
    }

    return {exit_code};
}
} // namespace dh::unreal_detail
