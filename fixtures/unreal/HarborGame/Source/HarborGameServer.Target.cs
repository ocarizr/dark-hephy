using UnrealBuildTool;

public class HarborGameServerTarget : TargetRules
{
    public HarborGameServerTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Server;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("HarborGame");
    }
}
