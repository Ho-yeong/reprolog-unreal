// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"
#include "ReprologBookmark.h"

/** What the bookmark window does, without its widgets. */
namespace ReprologBookmarkActions
{
	/** Every readable bookmark in the directory, newest first. */
	TArray<TSharedRef<FReprologBookmark>> LoadAll(const FString& Directory);

	/** Empty when the bookmark can be opened in the level editor, otherwise the reason it cannot. */
	FText GetProblem(const FReprologBookmark& Bookmark);

	/**
	 * Opens the bookmark's map if another one is open, after asking about unsaved changes, and moves the level viewport's camera
	 * to the bookmark's camera. False when there is a problem or the user cancels.
	 */
	bool GoTo(const FReprologBookmark& Bookmark);

	/** Replaces the note in the file. Everything else in the file stays as it is on disk. */
	bool SetNote(const FString& Directory, const FString& Id, const FString& Note);

	/** Deletes the bookmark and its screenshot for good. */
	bool Delete(const FString& Directory, const FReprologBookmark& Bookmark);

	/** Full path of the screenshot. Empty when the bookmark has none. */
	FString GetScreenshotFile(const FString& Directory, const FReprologBookmark& Bookmark);
}
