// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"
#include "ReprologBookmark.h"

class APawn;

/** Puts a bookmark's player values back into a running game. */
namespace ReprologRestore
{
	/** What Play from Here passes on. */
	struct FState
	{
		FString BookmarkId;
		TArray<FReprologBookmarkValue> Values;
		TMap<FString, FString> Contexts;
	};

	struct FResult
	{
		/** Names of the values that were put back, with the text that was put. */
		TArray<FReprologBookmarkValue> Restored;
		/** Names of the values that were not found or could not be put back. */
		TArray<FString> Missing;
		/** Objects that have a ReprologRestore function and were called. */
		TArray<FString> Called;
	};

	/**
	 * Puts the values into the pawn, its controller, player state, their components and Gameplay Ability System attributes, then calls
	 * ReprologRestore in the game. Does nothing when the pawn's game has no authority, as on a client.
	 */
	FResult Restore(APawn& Pawn, const FState& State);

	/** The restored values that now differ, as "Health 30.00 -> 100.00". */
	TArray<FString> FindChanged(APawn& Pawn, const TArray<FReprologBookmarkValue>& Restored);
}
