#include <CppUnitTest.h>
#include <concepts>
#include <darkhephy/engine_contracts/engine.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh::engine
{
namespace
{
class OfflineProvider final : public DescribePort
{
    EngineAdapter describe() const override
    {
        static constexpr Capability capabilities[]{Capability::Packaging};
        return {"fixture", capabilities};
    }
};

static_assert(!std::derived_from<OfflineProvider, ProbePort>);
static_assert(!std::derived_from<OfflineProvider, LowerPort>);
static_assert(!std::derived_from<OfflineProvider, CollectPort>);
} // namespace

TEST_CLASS(EngineContractsTest)
{
  public:
    TEST_METHOD(OfflineProviderNeedsNoOtherPorts)
    {
        const OfflineProvider provider;
        const DescribePort &port = provider;
        const auto metadata = port.describe();
        Assert::IsTrue(metadata.provider == "fixture");
        Assert::IsTrue(metadata.capabilities.size() == 1);
    }

    TEST_METHOD(UnsupportedAndBlockedRemainDistinct)
    {
        ProbeResult probe;
        probe.adapter = {"fixture", {}};
        Assert::IsTrue(probe.eligibility(Capability::StrictPackage) == Status::Unsupported);
        static constexpr Capability capabilities[]{Capability::StrictPackage};
        probe.adapter.capabilities = capabilities;
        probe.blockers.push_back({Capability::StrictPackage, "required SDK missing"});
        Assert::IsTrue(probe.eligibility(Capability::StrictPackage) == Status::Blocked);
    }

    TEST_METHOD(SmokeRequiresPassingCompletionAndAnExecutedTest)
    {
        const SmokeEvidence count_only{"index.json", "automation.log", 1};
        const SmokeEvidence zero{"index.json", "automation.log", 0, SmokeOutcome::Passed};
        const SmokeEvidence complete{"index.json", "automation.log", 1, SmokeOutcome::Passed};
        Assert::IsTrue(collect_evidence(EvidenceKind::Smoke, {0, count_only}).status ==
                       Status::EvidenceUnavailable);
        Assert::IsTrue(collect_evidence(EvidenceKind::Smoke, {0, zero}).status ==
                       Status::EvidenceUnavailable);
        Assert::IsTrue(collect_evidence(EvidenceKind::Smoke, {0, complete}).status == Status::Ready);
        Assert::IsTrue(collect_evidence(EvidenceKind::Smoke, {47, complete}).status ==
                       Status::ExecutionFailed);
    }

    TEST_METHOD(StrictEvidenceNeverFallsBackToOrdinaryPackage)
    {
        const CompletedOperation ordinary{0, PackageEvidence{"archive", false}};
        const CompletedOperation verified{0, PackageEvidence{"archive", true}};
        const CompletedOperation failed{47, PackageEvidence{"archive", true}};
        Assert::IsTrue(collect_evidence(EvidenceKind::Package, ordinary).status == Status::Ready);
        Assert::IsTrue(collect_evidence(EvidenceKind::StrictPackage, ordinary).status ==
                       Status::EvidenceUnavailable);
        Assert::IsTrue(collect_evidence(EvidenceKind::StrictPackage, verified).status == Status::Ready);
        Assert::IsTrue(collect_evidence(EvidenceKind::StrictPackage, failed).status ==
                       Status::ExecutionFailed);
    }
};
} // namespace dh::engine
