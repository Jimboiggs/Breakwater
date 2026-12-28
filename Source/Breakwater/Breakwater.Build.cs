using UnrealBuildTool;

public class Breakwater : ModuleRules
{
	public Breakwater(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "ApplicationCore", "InputCore", "EnhancedInput", "AIModule", "PhysicsCore",
			"Slate", "SlateCore", "RenderCore", "RHI", "Json", "ImageCore"
		});

		PublicIncludePaths.Add(ModuleDirectory);
	}
}
