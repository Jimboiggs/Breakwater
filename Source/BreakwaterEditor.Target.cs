using UnrealBuildTool;

public class BreakwaterEditorTarget : TargetRules
{
	public BreakwaterEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "Breakwater", "BreakwaterSetup" });
	}
}
