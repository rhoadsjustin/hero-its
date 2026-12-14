using UnrealBuildTool;

public class HeroRTSTarget : TargetRules
{
	public HeroRTSTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("HeroRTS");
	}
}
