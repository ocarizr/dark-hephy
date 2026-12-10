using UnrealBuildTool;

public class MarinaTarget : TargetRules
{
    public MarinaTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("HarborGame");
    }
}
