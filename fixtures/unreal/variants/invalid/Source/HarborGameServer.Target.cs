using UnrealBuildTool;

public class WrongHarborServerTarget : TargetRules
{
    public WrongHarborServerTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Server;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("HarborGame");
    }
}
