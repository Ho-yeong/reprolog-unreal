// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

using UnrealBuildTool;

public class ReprologEditor : ModuleRules
{
	public ReprologEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.Add("Core");
		PrivateDependencyModuleNames.AddRange(new string[] { "CoreUObject", "Engine", "EnhancedInput", "InputCore", "Json", "ReprologRuntime", "Settings", "UnrealEd" });
	}
}
