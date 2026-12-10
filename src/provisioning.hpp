#pragma once
#include "provisioning_types.hpp"
#include <stdexcept>
#include <stop_token>

namespace dh::provisioning
{
enum class Outcome
{
    Installed,
    Reused
};

class Error : public std::runtime_error
{
  public:
    Error(Failure failure, std::string reason) : std::runtime_error(std::move(reason)), failure(failure)
    {
    }

    Failure failure;
};

// Resolves operator policy and inspects input without executing or writing anything.
Preview preview(const environment::RequirementId &id, const environment::VersionConstraint &required,
                const std::filesystem::path &root, const Grants &grants);

// The caller supplies current operator policy, independently of the proposed action.
Outcome prepare(const Action &action, const std::filesystem::path &root, const Grants &grants,
                std::stop_token stop = {});
} // namespace dh::provisioning
