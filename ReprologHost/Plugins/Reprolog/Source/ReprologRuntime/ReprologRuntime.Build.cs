// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

using UnrealBuildTool;

public class ReprologRuntime : ModuleRules
{
	public ReprologRuntime(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "DeveloperSettings", "InputCore" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Engine", "EnhancedInput" });
	}
}
