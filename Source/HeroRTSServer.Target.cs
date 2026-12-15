using UnrealBuildTool;

// Dedicated server target, so milestone 3 (PlayFab servers) can build without a rewrite.
// Needs a source build of the engine to compile; launcher builds can ignore it.
public class HeroRTSServerTarget : TargetRules
{
	public HeroRTSServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("HeroRTS");
	}
}
