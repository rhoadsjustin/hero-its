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
			"AIModule",
			"GameplayTasks",
			"NavigationSystem",
			"DeveloperSettings"
		});

		PublicIncludePaths.Add(ModuleDirectory);
	}
}
