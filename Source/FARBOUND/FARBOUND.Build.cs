// 空谈误国 实干兴邦.

using UnrealBuildTool;

public class FARBOUND : ModuleRules
{
	public FARBOUND(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// 扁平目录结构，把模块根目录加入包含路径（"Character/FarboundCharacter.h" 才可解析）。
		PublicIncludePaths.Add(ModuleDirectory);
	
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"LyraGame",
			"GameplayTags",
			"PhysicsCore",
			"SmartObjectsModule",
			"MotionWarping",
			"ContextualAnimation",
			"NavigationSystem"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {  });

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
