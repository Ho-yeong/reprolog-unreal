// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"

class FProperty;

/** How player values are read, shared by the value log, bookmarks and Play from Here. */
namespace ReprologValues
{
	/** Numbers, bools, enums and gameplay attributes as text, decimals with two places. Empty for every other type, so text is never read. */
	REPROLOGRUNTIME_API FString Read(const FProperty& Property, const void* Container);

	/** A decimal number with two places, as values are written. */
	REPROLOGRUNTIME_API FString DecimalToText(double Value);
}
