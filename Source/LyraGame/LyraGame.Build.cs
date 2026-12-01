// LyraGame 兼容模块：保留 Lyra 原生的动画/移动/物理材质类，
// 让从 Lyra 迁移过来的 AnimBP 与资产仍能按 /Script/LyraGame.* 加载。

using UnrealBuildTool;

public class LyraGame : ModuleRules
{
	public LyraGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// 模块采用 Lyra 的扁平目录结构（无 Public/Private），把模块根目录加入包含路径，
		// 这样 "Animation/LyraAnimInstance.h" 这类写法才能解析。
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameplayTags",
			"GameplayTasks",
			"GameplayAbilities",
			"PhysicsCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });
	}
}
