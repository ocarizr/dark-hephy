using UnrealBuildTool;

public class HarborSignals : ModuleRules
{
    public HarborSignals(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        CppStandard = CppStandardVersion.Cpp20;
        PublicDependencyModuleNames.AddRange(new[] { "Core" });
    }
}
