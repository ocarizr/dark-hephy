#pragma once

#include <algorithm>
#include <darkhephy/engine_contracts/binding.hpp>
#include <darkhephy/environment/contracts/observation.hpp>
#include <darkhephy/models/operation.hpp>
#include <variant>

namespace dh::engine
{
enum class Status
{
    Ready,
    Unsupported,
    Blocked,
    ExecutionFailed,
    EvidenceUnavailable,
};

struct CapabilityBlocker
{
    Capability capability;
    std::string diagnostic;
};

struct ProbeRequest
{
    std::filesystem::path root;
    HostTarget host;
    bool inspect_package_variants = false;
    std::filesystem::path project{};
};

struct EngineIdentity
{
    std::filesystem::path installation;
    std::optional<environment::Version> version;
    std::optional<std::string> build_id;
    std::optional<std::string> revision;
};

struct BuildVariant
{
    build::BuildSpecification specification;
    std::optional<std::string> target;
    Status status;
    std::string diagnostic;
};

struct Requirement
{
    Capability capability;
    environment::Observation observation;
};

struct ProbeResult
{
    EngineAdapter adapter{};
    EngineIdentity identity;
    std::vector<CapabilityBlocker> blockers;
    std::vector<Requirement> requirements;
    std::vector<BuildVariant> variants;

    Status eligibility(Capability capability) const
    {
        if (std::ranges::find(adapter.capabilities, capability) == adapter.capabilities.end())
        {
            return Status::Unsupported;
        }

        return std::ranges::find(blockers, capability, &CapabilityBlocker::capability) == blockers.end()
                   ? Status::Ready
                   : Status::Blocked;
    }
};

enum class Effect
{
    RunTool,
    WriteOutput,
    WriteBuildState,
};

enum class EvidenceKind
{
    ToolCompletion,
    Build,
    Smoke,
    Package,
    StrictPackage,
};

struct BuildEvidence
{
    std::filesystem::path receipt;
    bool operator==(const BuildEvidence &) const = default;
};

enum class SmokeOutcome
{
    Unverified,
    Passed,
};

struct SmokeEvidence
{
    std::filesystem::path report;
    std::filesystem::path log;
    unsigned count{};
    SmokeOutcome outcome = SmokeOutcome::Unverified;
    bool operator==(const SmokeEvidence &) const = default;
};

struct PackageEvidence
{
    std::filesystem::path archive;
    bool inventory_verified;
    bool operator==(const PackageEvidence &) const = default;
};

using Product = std::variant<std::monostate, BuildEvidence, SmokeEvidence, PackageEvidence>;

struct CompletedOperation
{
    int exit_code;
    Product product{};
    std::string diagnostic{};
};

inline Product package_evidence(bool available, const std::filesystem::path &path, bool inventory_verified)
{
    if (available)
    {
        return PackageEvidence{path, inventory_verified};
    }

    return {};
}

struct Collection
{
    Status status;
    Product product{};
    std::string diagnostic{};
};

inline bool matches_evidence(EvidenceKind expected, const Product &product)
{
    switch (expected)
    {
    case EvidenceKind::ToolCompletion:
        return true;
    case EvidenceKind::Build:
        if (const auto *build = std::get_if<BuildEvidence>(&product))
        {
            return !build->receipt.empty();
        }

        return false;
    case EvidenceKind::Smoke:
        if (const auto *smoke = std::get_if<SmokeEvidence>(&product))
        {
            return !smoke->report.empty() && !smoke->log.empty() && smoke->count > 0 &&
                   smoke->outcome == SmokeOutcome::Passed;
        }

        return false;
    case EvidenceKind::Package:
    case EvidenceKind::StrictPackage:
        if (const auto *package = std::get_if<PackageEvidence>(&product))
        {
            return !package->archive.empty() &&
                   (expected != EvidenceKind::StrictPackage || package->inventory_verified);
        }

        return false;
    }

    return false;
}

inline Collection collect_evidence(EvidenceKind expected, const CompletedOperation &completed)
{
    if (completed.exit_code != 0)
    {
        return {Status::ExecutionFailed, {}, completed.diagnostic};
    }

    if (!matches_evidence(expected, completed.product))
    {
        return {Status::EvidenceUnavailable, {}, completed.diagnostic};
    }

    return {Status::Ready, completed.product};
}

struct Invocation
{
    std::filesystem::path executable;
    std::vector<std::string> arguments;
    bool operator==(const Invocation &) const = default;
};

enum class Action
{
    Compile,
    PackageVariant,
    PackageSelected,
};

using Work = std::variant<Invocation, Action>;

struct LoweredOperation
{
    Status status;
    std::vector<Work> work{};
    std::vector<Effect> effects{};
    std::vector<std::filesystem::path> writable{};
    EvidenceKind expected = EvidenceKind::ToolCompletion;
    std::string diagnostic{};
};

struct LowerRequest
{
    const ProbeResult &probe;
    const BoundOperation &bound;
    HostTarget host;
    const std::filesystem::path &project;
    const std::filesystem::path &output;
    std::span<const Product> predecessors{};
};

struct DescribePort
{
    virtual ~DescribePort() = default;
    virtual EngineAdapter describe() const = 0;
};

struct ProbePort
{
    virtual ~ProbePort() = default;
    virtual ProbeResult probe(const ProbeRequest &request) const = 0;
};

struct LowerPort
{
    virtual ~LowerPort() = default;
    virtual LoweredOperation lower(const LowerRequest &request) const = 0;
};

struct CollectPort
{
    virtual ~CollectPort() = default;
    virtual Collection collect(EvidenceKind expected, const CompletedOperation &completed) const = 0;
};
} // namespace dh::engine
