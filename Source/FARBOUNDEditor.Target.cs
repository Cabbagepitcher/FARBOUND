// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class FARBOUNDEditorTarget : TargetRules
{
	public FARBOUNDEditorTarget( TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("FARBOUND");
		ExtraModuleNames.Add("LyraGame");
		ExtraModuleNames.Add("FarboundEditor");
	}
}
