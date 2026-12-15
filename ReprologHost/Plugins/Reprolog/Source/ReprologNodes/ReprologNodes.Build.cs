// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

using UnrealBuildTool;

public class ReprologNodes : ModuleRules
{
	public ReprologNodes(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "BlueprintGraph" });
		PrivateDependencyModuleNames.AddRange(new string[] { "KismetCompiler", "ReprologRuntime", "UnrealEd" });
	}
}
