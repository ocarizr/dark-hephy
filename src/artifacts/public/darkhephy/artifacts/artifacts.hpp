#pragma once

#include "darkhephy/artifacts/artifact_file_evidence.hpp"
#include "darkhephy/artifacts/contracts/publication_receipts.hpp"
#include <darkhephy/models/json.hpp>

namespace dh::artifacts
{
using dh::json_string;

#ifdef _WIN32
std::string sha256(std::string_view contents);
FileEvidence copy_verified_file(const std::filesystem::path &source, const std::filesystem::path &target,
                                const std::function<void()> &checkpoint);
#endif
} // namespace dh::artifacts
