// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

using UnrealBuildTool;
using System.Collections.Generic;

public class ReprologHostTarget : TargetRules
{
	public ReprologHostTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V6;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_7;
		ExtraModuleNames.Add("ReprologHost");
	}
}
