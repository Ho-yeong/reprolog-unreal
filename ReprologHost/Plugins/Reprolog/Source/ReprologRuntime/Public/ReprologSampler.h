// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"

class FReprologWriter;
class UWorld;

/** Writes player and camera position, game time and frame rate ten times a second, and a line for each hitch. Logs hitches even when the app is not running. Game thread only. */
class REPROLOGRUNTIME_API FReprologSampler final
{
public:
	explicit FReprologSampler(FReprologWriter& InWriter);
	~FReprologSampler();

	FReprologSampler(const FReprologSampler&) = delete;
	FReprologSampler& operator=(const FReprologSampler&) = delete;

private:
	void OnEndFrame();
	void WriteSample(const UWorld& World, double FramesPerSecond) const;
	void WriteHitch(const UWorld& World, double FrameMs) const;

	FReprologWriter& Writer;

	/** Time of the previous frame's end. Zero when that frame had no recorded world. */
	uint64 LastFrameCycles = 0;
	uint64 LastSampleCycles = 0;
	double WorstFrameMs = 0.0;
	int32 FramesSinceSample = 0;
};
