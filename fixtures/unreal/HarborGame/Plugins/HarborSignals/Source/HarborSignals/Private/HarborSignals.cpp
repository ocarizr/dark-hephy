#include "HarborSignals.h"
#include "Modules/ModuleManager.h"

bool HarborSignals::IsChannelOpen(EChannel Channel)
{
    return Channel == EChannel::Harbor;
}

IMPLEMENT_MODULE(FDefaultModuleImpl, HarborSignals);
