using UnrealBuildTool;

public class ClansGAME : ModuleRules
{
    public ClansGAME(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "CoreOnline", "Niagara", "MeshConversion", "StaticMeshDescription", "MeshDescription", "EngineSettings", "RenderCore", "RHI" });
    }
}
