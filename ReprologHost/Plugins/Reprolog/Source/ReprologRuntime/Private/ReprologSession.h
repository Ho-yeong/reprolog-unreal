// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"

/** Builds the content of session-<pid>.json. Game thread only. */
FString BuildReprologSessionJson(bool bPlayInEditor);
