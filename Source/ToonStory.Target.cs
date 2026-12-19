// Copyright (c) 2026 Mochilist. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class ToonStoryTarget : TargetRules
{
	public ToonStoryTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
		ExtraModuleNames.Add("ToonStory");
		ExtraModuleNames.Add("TBOnlineMode");
	}
}
