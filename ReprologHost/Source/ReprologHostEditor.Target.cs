// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

using UnrealBuildTool;
using System.Collections.Generic;

public class ReprologHostEditorTarget : TargetRules
{
	public ReprologHostEditorTarget( TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V5;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_5;
		ExtraModuleNames.Add("ReprologHost");
	}
}
