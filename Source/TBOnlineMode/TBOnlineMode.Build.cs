// Copyright (c) 2026 Mochilist. All Rights Reserved.

using UnrealBuildTool;

public class TBOnlineMode : ModuleRules
{
	public TBOnlineMode(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.Add("Core");
	}
}
