// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"

/**
 * Finds projects without C++ code whose packaged game would stop at the start, because the engine does not build this plugin for it.
 * It happens when the plugin is in the project's Plugins folder and its .uplugin does not say "EnabledByDefault": false.
 * Unreal's BuildPlugin command removes that line.
 */
namespace ReprologPackageCheck
{
	bool IsLeftOutOfPackages();

	/** Writes the line to the .uplugin and turns the plugin on in the .uproject, so that it stays on. */
	bool Fix(FText& OutError);

	/** Shows a notification with a Fix button when it is needed. */
	void ShowNotice();
}
