// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "Engine/World.h"
#include "UObject/WeakObjectPtr.h"

class FReprologWriter;

/** Writes map and level streaming events of game and PIE worlds, and keeps the session file current. Game thread only. */
class REPROLOGRUNTIME_API FReprologWorldEvents final
{
public:
	explicit FReprologWorldEvents(FReprologWriter& InWriter);
	~FReprologWorldEvents();

	FReprologWorldEvents(const FReprologWorldEvents&) = delete;
	FReprologWorldEvents& operator=(const FReprologWorldEvents&) = delete;

private:
	bool Tick(float DeltaSeconds);
	void OnWorldStarted(const FActorsInitializedParams& Params);
	void OnWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void OnLevelAdded(ULevel* Level, UWorld* World);
	void OnLevelRemoved(ULevel* Level, UWorld* World);

	void WriteMap(const TCHAR* Type, const UWorld& World);
	void WriteLevel(const TCHAR* Type, const ULevel* Level, const UWorld* World);
	void UpdateSession();

	FReprologWriter& Writer;
	TArray<TWeakObjectPtr<UWorld>> Worlds;
	FTSTicker::FDelegateHandle TickHandle;
	bool bWasListening = false;
};
