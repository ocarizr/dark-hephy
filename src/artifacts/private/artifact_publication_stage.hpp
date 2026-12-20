#pragma once

#include "darkhephy/artifacts/verified_product.hpp"

namespace dh::artifacts
{
void verify_archive_stage(const VerifiedProduct &product, const std::function<void()> &checkpoint);
}
