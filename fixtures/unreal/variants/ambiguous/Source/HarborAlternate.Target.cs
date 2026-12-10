using UnrealBuildTool;

public class HarborAlternateTarget : TargetRules
{
    public HarborAlternateTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("HarborGame");
    }
}
