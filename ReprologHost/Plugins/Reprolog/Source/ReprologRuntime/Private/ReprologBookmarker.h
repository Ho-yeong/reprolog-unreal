// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "Async/Future.h"
#include "Containers/Ticker.h"
#include "CoreMinimal.h"

class FReprologWriter;
class IConsoleObject;
class IInputProcessor;
class UReprologValueWatcher;
class UWorld;
struct FReprologBookmark;

/** Saves a bug bookmark when the bookmark key is pressed in a game viewport, or on the Reprolog.Bookmark console command. */
class FReprologBookmarker final
{
public:
	FReprologBookmarker(FReprologWriter& InWriter, const UReprologValueWatcher& InValueWatcher);
	~FReprologBookmarker();

	FReprologBookmarker(const FReprologBookmarker&) = delete;
	FReprologBookmarker& operator=(const FReprologBookmarker&) = delete;

	/** Collects the game state now. The files are written at the next tick, outside of input handling. */
	void Request(UWorld& World);

private:
	void Finish(FReprologBookmark& Bookmark, UWorld* World);
	bool TakeScreenshot(const UWorld& World, const FString& File);

	FReprologWriter& Writer;
	const UReprologValueWatcher& ValueWatcher;
	TSharedPtr<IInputProcessor> KeyListener;
	IConsoleObject* Command = nullptr;
	FTSTicker::FDelegateHandle FinishHandle;
	TFuture<void> ImageTask;
	FString LastId;
};
