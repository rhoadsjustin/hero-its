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
			"DeveloperSettings",
			"AIModule", // IGenericTeamAgentInterface for friend-or-foe; AI controllers for workers
			"GameplayTasks",
			"NavigationSystem",
			"GameplayAbilities",
			"GameplayTags",
			"Slate", // sharp HUD text
			"SlateCore"
		});

		PublicIncludePaths.Add(ModuleDirectory);
	}
}
