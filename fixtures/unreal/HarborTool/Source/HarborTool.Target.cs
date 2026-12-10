using UnrealBuildTool;

[SupportedPlatforms(UnrealPlatformClass.Desktop)]
public class HarborToolTarget : TargetRules
{
    public HarborToolTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Program;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        LinkType = TargetLinkType.Monolithic;
        LaunchModuleName = "HarborTool";
        bCompileAgainstEngine = false;
        bCompileAgainstCoreUObject = false;
        bCompileAgainstApplicationCore = false;
        bIsBuildingConsoleApplication = true;
    }
}
