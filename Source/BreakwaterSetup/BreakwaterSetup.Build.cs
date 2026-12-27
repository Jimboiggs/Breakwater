using UnrealBuildTool;

public class BreakwaterSetup : ModuleRules
{
	public BreakwaterSetup(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "Breakwater", "UnrealEd", "AssetTools", "AssetRegistry", "MaterialEditor", "AudioEditor",
			"PhysicsUtilities", "PhysicsCore", "ImageCore", "MeshDescription", "StaticMeshDescription", "RenderCore", "RHI", "Json"
		});
	}
}
