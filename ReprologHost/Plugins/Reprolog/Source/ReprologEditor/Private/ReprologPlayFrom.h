// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"
#include "ReprologRestore.h"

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

		/** Values to put back once the game runs. */
		TOptional<ReprologRestore::FState> Restore;
	};

	/** With the bookmark's values when Restore Values is on in the editor preferences. */
	FPlace GetPlace(const FReprologBookmark& Bookmark);

	/** Starts Play In Editor in the open map. Puts the player's pawn at the place as soon as it exists. False when already playing. */
	bool Start(const FPlace& Place);

	/** Opens the bookmark's map first. False when that fails or the user cancels. */
	bool Start(const FReprologBookmark& Bookmark);

	/** Stops waiting for a pawn. */
	void Cancel();
}
