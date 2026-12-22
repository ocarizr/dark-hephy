#pragma once

#include <darkhephy/engine_contracts/engine.hpp>

namespace dh::conformance
{
enum class SmokeFault
{
    None,
    NativeFailure,
    MissingReport,
    InvalidReport,
    Incomplete,
    Failed,
    WrongOutput,
};

class SyntheticEngine final : public engine::DescribePort,
                              public engine::ProbePort,
                              public engine::LowerPort,
                              public engine::CollectPort
{
  public:
    explicit SyntheticEngine(SmokeFault fault = SmokeFault::None) : fault(fault)
    {
    }

    EngineAdapter describe() const override;
    engine::ProbeResult probe(const engine::ProbeRequest &request) const override;
    engine::LoweredOperation lower(const engine::LowerRequest &request) const override;
    engine::Collection collect(engine::EvidenceKind kind,
                               const engine::CompletedOperation &completed) const override;
    engine::CompletedOperation perform(const engine::Work &work) const;

    mutable std::vector<std::string> events;

  private:
    SmokeFault fault;
};
} // namespace dh::conformance
