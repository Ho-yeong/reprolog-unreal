// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"

/** Builds the content of session-<pid>.json. Game thread only. */
REPROLOGRUNTIME_API FString BuildReprologSessionJson(bool bPlayInEditor);

/**
 * Set by the editor module, whose setting turns key name recording on. Called on the game thread when the session is built.
 * Pass an empty function to remove it.
 */
REPROLOGRUNTIME_API void SetReprologKeyNamesQuery(TFunction<bool()> Query);
