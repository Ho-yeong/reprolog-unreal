// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"

struct FReprologBookmark;

/** Starts Play In Editor at a given place. */
namespace ReprologPlayFrom
{
	struct FPlace
	{
		/** Where the pawn stands. */
		FVector Location = FVector::ZeroVector;

		/** Where the player looks. */
		FRotator View = FRotator::ZeroRotator;

		/** Which way the pawn faces, when known. */
		TOptional<FRotator> Pawn;
	};

	/**
	 * Reads a "BugItGo X Y Z Pitch Yaw Roll" line, also from the middle of a longer text. Commas are allowed and the rotation can be left out.
	 * False when the text has no such line.
	 */
	bool ParseBugItGo(const FString& Text, FPlace& OutPlace);

	FPlace GetPlace(const FReprologBookmark& Bookmark);

	/** Starts Play In Editor in the open map. Puts the player's pawn at the place as soon as it exists. False when already playing. */
	bool Start(const FPlace& Place);

	/** Opens the bookmark's map first. False when that fails or the user cancels. */
	bool Start(const FReprologBookmark& Bookmark);

	/** Stops waiting for a pawn. */
	void Cancel();
}
