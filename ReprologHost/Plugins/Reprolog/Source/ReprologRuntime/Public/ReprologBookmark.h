// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"

/** A watched player value at the time of the bookmark. */
struct FReprologBookmarkValue
{
	FString Name;
	FString Value;
	FString Owner;
};

/** One bug bookmark: where the player was and what the game state was. Stored as <id>.json, with the screenshot in <id>.png. */
struct REPROLOGRUNTIME_API FReprologBookmark
{
	/** Local date and time, also the file name. */
	FString Id;
	FDateTime CreatedUtc = FDateTime(0);

	/** QueryPerformanceCounter ticks. Only comparable within one run of the computer. */
	uint64 Cycles = 0;

	FString Map;
	double GameTime = 0.0;
	int64 Frame = 0;

	/** Class path of the pawn. Empty when the player had none. */
	FString PawnClass;
	FVector PawnLocation = FVector::ZeroVector;
	FRotator PawnRotation = FRotator::ZeroRotator;
	FVector CameraLocation = FVector::ZeroVector;
	FRotator CameraRotation = FRotator::ZeroRotator;
	double CameraFov = 0.0;

	TArray<FReprologBookmarkValue> Values;
	TMap<FString, FString> Contexts;

	FString Engine;
	FString Build;
	FString ProjectVersion;

	/** File name of the screenshot. Empty when there is none. */
	FString Screenshot;
	FString Note;

	/** Console command that goes back to this place, in the format of the engine's BugIt command. */
	FString GetBugItGo() const;

	/** Writes <id>.json. Replaces the file in one step, so a reader never sees half of it. */
	bool Save(const FString& Directory) const;

	/** False when the file cannot be read or is not a bookmark. */
	static bool Load(const FString& File, FReprologBookmark& OutBookmark);

	/** Saved/Reprolog/Bookmarks of this project. */
	static FString GetDirectory();
};
