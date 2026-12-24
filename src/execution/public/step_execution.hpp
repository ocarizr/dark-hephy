#pragma once

#include <engine_contracts/adapter.hpp>
#include <functional>
#include <result/result.hpp>

namespace dh
{
class ResolvedPlan;
struct ResolvedStep;
struct EnvironmentPlan;
} // namespace dh

namespace dh::execution
{
enum class Status
{
    Succeeded,
    Failed,
    Cancelled,
};

struct EngineResult
{
    engine::Status status;
    engine::EvidenceKind expected;
    int native_exit_code = 0;
    engine::Product evidence{};
    std::string diagnostic{};
    std::filesystem::path output{};
};

struct StepResult
{
    size_t index;
    Operation operation;
    Status status = Status::Succeeded;
    std::optional<EngineResult> engine{};
};

struct Result
{
    std::string workflow;
    HostTarget host;
    Status status = Status::Succeeded;
    int exit_code = 0;
    std::vector<StepResult> steps{};
    std::optional<Error> failure{};
};

struct Effects;
using Cancellation = std::function<bool()>;
using RunWork =
    std::function<dh::Result<engine::CompletedOperation>(const engine::LowerRequest &, const engine::Work &)>;

class Step
{
  public:
    size_t index() const;
    const ResolvedStep &resolved() const;

    dh::Result<std::reference_wrapper<const EngineResult>> run_engine(const engine::ProbeResult &observed,
                                                                      const std::filesystem::path &project,
                                                                      const std::filesystem::path &output,
                                                                      const engine::LowerPort &lower,
                                                                      const engine::CollectPort &collect,
                                                                      const RunWork &run);

  private:
    friend Result execute(const ResolvedPlan &, const Effects &);
    Step(const ResolvedStep &step, HostTarget host, const Cancellation &cancelled, StepResult &result);

    const ResolvedStep &step;
    HostTarget host;
    const Cancellation &cancelled;
    StepResult &result;
};

using StepEffect = std::function<dh::Result<int>(Step &)>;

struct Effects
{
    std::function<dh::Result<void>(const EnvironmentPlan &)> verify_environment{};
    std::function<dh::Result<void>()> before_step{};
    StepEffect secret{};
    StepEffect editor{};
    StepEffect publish{};
    StepEffect engine{};
    Cancellation cancelled{};
};

Result execute(const ResolvedPlan &plan, const Effects &effects);
} // namespace dh::execution
