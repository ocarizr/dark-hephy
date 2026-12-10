#include "HarborSignals.h"
#include "Modules/ModuleManager.h"

class FHarborGameModule final : public FDefaultGameModuleImpl
{
  public:
    void StartupModule() override
    {
        ensure(HarborSignals::IsChannelOpen(HarborSignals::EChannel::Harbor));
    }
};

IMPLEMENT_PRIMARY_GAME_MODULE(FHarborGameModule, HarborGame, "HarborGame");
