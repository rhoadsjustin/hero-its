using UnrealBuildTool;

public class HeroRTS : ModuleRules
{
	public HeroRTS(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"NetCore",
			"AIModule", // also IGenericTeamAgentInterface for friend-or-foe
			"GameplayTasks",
			"NavigationSystem",
			"DeveloperSettings"
		});

		PublicIncludePaths.Add(ModuleDirectory);
	}
}
