#include "HarborSignals.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHarborChannelTest, "HarborGame.Runtime.Channel",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext |
                                     EAutomationTestFlags::ProductFilter)

bool FHarborChannelTest::RunTest(const FString &)
{
    TestTrue(TEXT("The harbor channel is open"),
             HarborSignals::IsChannelOpen(HarborSignals::EChannel::Harbor));
    TestFalse(TEXT("The reserve channel is closed"),
              HarborSignals::IsChannelOpen(HarborSignals::EChannel::Reserve));
    return true;
}
#endif
