// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "ReprologBookmark.h"
#include "UObject/Object.h"

#include "ReprologValueWatcher.generated.h"

class APawn;
class UActorComponent;
class UReprologScriptListener;

/**
 * Logs changes of the player values listed in the settings, such as Health.
 * Reads variables by name ten times a second. Gameplay Ability System attributes also report each change themselves.
 * Text variables are never read.
 */
UCLASS(Transient)
class UReprologValueWatcher : public UObject
{
	GENERATED_BODY()

public:
	void Start();
	void Stop();

	/** The watched values of one pawn at this moment. */
	TArray<FReprologBookmarkValue> ReadValues(const APawn& Pawn) const;

private:
	struct FWatchedValue
	{
		TWeakObjectPtr<APawn> Pawn;
		TWeakObjectPtr<UObject> Owner;
		FName Name;
		FString Last;

		// How often and in how small steps the value changes, counted per second.
		double WindowStart = 0.0;
		int32 WindowChanges = 0;
		double WindowStep = 0.0;
		double PreviousStep = 0.0;
		bool bFrequent = false;

		// Small changes that are not written yet.
		int32 PendingChanges = 0;
		double PendingSince = 0.0;
		FString PendingOld;
		FString PendingOwner;
	};

	bool Tick(float DeltaSeconds);
	void Rescan(const TArray<APawn*>& Pawns);
	void AddValues(APawn& Pawn, UObject& Owner, UActorComponent* AbilitySystem);
	void ListenToAttribute(APawn& Pawn, UObject& AttributeSet, FProperty& Property, UActorComponent& AbilitySystem);
	void ListenToEffects(APawn& Pawn, UActorComponent& AbilitySystem);
	void OnValue(FWatchedValue& Value, const FString& NewText);
	static bool IsSmallFrequentChange(FWatchedValue& Value, const FString& NewText, double Now);
	static void WritePending(FWatchedValue& Value);
	void OnWorldTearDown(UWorld* World);
	static void Write(const FWatchedValue& Value, const FString& Old, const FString& Owner, int32 Changes);
	void Reset();

	TArray<FWatchedValue> Values;
	TArray<TWeakObjectPtr<APawn>> KnownPawns;

	UPROPERTY()
	TArray<TObjectPtr<UReprologScriptListener>> Listeners;

	/** What the listeners above are connected to. Attribute name, or NAME_None for effects. */
	TSet<TPair<TWeakObjectPtr<UObject>, FName>> Connected;

	int32 TicksUntilRescan = 0;
	bool bWasListening = false;
	FTSTicker::FDelegateHandle TickHandle;
};
