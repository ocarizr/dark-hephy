using UnrealBuildTool;

public class HarborGameEditorTarget : TargetRules
{
    public HarborGameEditorTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("HarborGame");
        ExtraModuleNames.Add("HarborGameEditor");
    }
}
