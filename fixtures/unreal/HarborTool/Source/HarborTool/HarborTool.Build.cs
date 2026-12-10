using UnrealBuildTool;

public class HarborTool : ModuleRules
{
    public HarborTool(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        CppStandard = CppStandardVersion.Cpp20;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "Launch" });
    }
}
