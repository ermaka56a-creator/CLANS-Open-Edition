using UnrealBuildTool;

public class ClansGAMETarget : TargetRules
{
    public ClansGAMETarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("ClansGAME");
    }
}
