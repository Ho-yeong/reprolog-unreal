// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"
#include "ReprologWriter.h"

class UWorld;

namespace ReprologWorld
{
	/** True for game and PIE worlds. Editor and preview worlds are not recorded. */
	bool IsRecorded(const UWorld* World);

	/** Package name of the object's map without the PIE prefix. */
	FString GetPackageName(const UObject& Object);

	/** Writes the fields that name a world: map, and pie_instance in PIE. */
	REPROLOGRUNTIME_API void WriteFields(FReprologJsonWriter& Json, const UWorld& World);

	/** A number with a fixed count of decimals. Values that JSON cannot hold become null. */
	FString NumberToJson(double Value, int32 Decimals);
	void WriteNumber(FReprologJsonWriter& Json, const TCHAR* Name, double Value, int32 Decimals);
	void WriteVector(FReprologJsonWriter& Json, const TCHAR* Name, double X, double Y, double Z);
}
