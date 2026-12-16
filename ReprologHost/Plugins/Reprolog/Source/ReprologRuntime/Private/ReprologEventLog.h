// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "Async/Future.h"
#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "ReprologEventLog.generated.h"

class AActor;
class AController;
class APawn;
class UDamageType;
class ULocalPlayer;
class UWidget;
class UWorld;
struct FActorsInitializedParams;

/**
 * Writes LogReprolog lines for things the engine reports: possession, damage, destroyed pawns, maps, widgets,
 * save files and garbage collection. Works without the Reprolog app. Hitches are logged by FReprologSampler.
 * A UObject because the possession and damage delegates only take UFUNCTIONs.
 */
UCLASS(Transient)
class UReprologEventLog : public UObject
{
	GENERATED_BODY()

public:
	void Start();
	void Stop();

private:
	struct FSaveFile
	{
		FString Slot;
		FDateTime Modified;
		int64 Size = 0;
	};

	void OnWorldStarted(const FActorsInitializedParams& Params);
	void OnWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void OnActorDestroyed(AActor* Actor);
	void OnWidgetAdded(UWidget* Widget, ULocalPlayer* Player);
	void OnWidgetRemoved(UWidget* Widget);
	void OnPreGarbageCollect();
	void OnPostGarbageCollect();

	UFUNCTION()
	void OnPawnControllerChanged(APawn* Pawn, AController* Controller);

	UFUNCTION()
	void OnPawnDamaged(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);

	bool Tick(float DeltaSeconds);
	static TArray<FSaveFile> FindSaveFiles(const FString& Directory);
	void LogNewSaves(const TArray<FSaveFile>& Files, bool bFinal);

	TArray<TWeakObjectPtr<UWorld>> Worlds;

	/** Pawns a player has possessed, with the player controller. The controller is null after the player left the pawn. */
	TMap<TWeakObjectPtr<APawn>, TWeakObjectPtr<AController>> PlayerPawns;

	TSet<TWeakObjectPtr<UWidget>> ShownWidgets;

	TFuture<TArray<FSaveFile>> SaveScan;
	TMap<FString, FDateTime> KnownSaves;
	FDateTime PlayStarted;

	uint64 GarbageCollectCycles = 0;
	uint64 GarbageCollectFrame = 0;
	FTSTicker::FDelegateHandle TickHandle;
	FDelegateHandle WidgetAddedHandle;
	FDelegateHandle WidgetRemovedHandle;
};
