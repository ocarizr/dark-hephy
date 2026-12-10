#include "HarborSignals.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHarborEditorModuleTest, "HarborGame.Editor.Module",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHarborEditorModuleTest::RunTest(const FString &)
{
    TestTrue(TEXT("The editor uses the native harbor plugin"),
             HarborSignals::IsChannelOpen(HarborSignals::EChannel::Harbor));
    return true;
}
#endif
