#pragma once

#include "CoreTypes.h"

namespace HarborSignals
{
enum class EChannel : uint8
{
    Harbor,
    Reserve
};

HARBORSIGNALS_API bool IsChannelOpen(EChannel Channel);
} // namespace HarborSignals
