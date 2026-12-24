#pragma once

#include "adapter_internals.hpp"

namespace dh::unreal_detail
{
namespace fs = std::filesystem;
inline constexpr auto build_manifest_filename = "ubt-manifest.xml";
inline constexpr auto build_report_filename = "build-result.json";
inline constexpr auto receipt_snapshot_filename = "target-receipt.json";
enum class BuildOutcome
{
    Succeeded,
    Failed,
    Cancelled,
    Error,
    EvidenceUnavailable,
};

struct BinaryProduct
{
    fs::path path;
    std::uintmax_t size;
};

struct BuildEvidence
{
    std::string target;
    fs::path receipt;
    std::vector<BinaryProduct> binaries;
    fs::path engine_launch;
};

struct BuildReport
{
    std::vector<std::string> arguments;
    BuildOutcome outcome = BuildOutcome::Error;
    std::optional<int> exit_code{};
    std::optional<BuildEvidence> evidence{};
    std::string error{};
};

Result<BuildEvidence> collect_build_evidence(const fs::path &manifest, const ResolvedBuild &build,
                                             HostTarget host, const fs::path &project,
                                             const fs::path &engine);
Result<void> write_build_report(const fs::path &output, const UnrealTools &tools, const fs::path &project,
                                const ResolvedBuild &build, const BuildReport &report);
} // namespace dh::unreal_detail
