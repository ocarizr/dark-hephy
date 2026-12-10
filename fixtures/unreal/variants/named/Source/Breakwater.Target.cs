using UnrealBuildTool;

public class BreakwaterTarget : TargetRules
{
    public BreakwaterTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Client;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("HarborGame");
    }
}
