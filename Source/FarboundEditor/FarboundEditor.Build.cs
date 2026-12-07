// FarboundEditor：编辑器专用模块，提供图导出与图修改工具。

using UnrealBuildTool;

public class FarboundEditor : ModuleRules
{
	public FarboundEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"UnrealEd",
			"FARBOUND",
			"LyraGame",
			"BlueprintGraph",
			"Kismet",
			"EditorScriptingUtilities",
			"EnhancedInput",
			"InputEditor",
			"AssetTools",
			"AssetRegistry",
			"Json",
			"JsonUtilities",
			"AnimGraph",
			"AnimGraphRuntime",
			"SmartObjectsModule",
			"MotionWarping",
			"ContextualAnimation"
		});
	}
}
