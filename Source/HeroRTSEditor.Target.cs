using UnrealBuildTool;

public class HeroRTSEditorTarget : TargetRules
{
	public HeroRTSEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("HeroRTS");
	}
}
