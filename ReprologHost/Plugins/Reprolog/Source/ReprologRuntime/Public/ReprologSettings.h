// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "InputCoreTypes.h"

#include "ReprologSettings.generated.h"

class UInputAction;

/** Project Settings > Plugins > Reprolog. Saved to DefaultGame.ini, so the whole team shares it. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Reprolog"))
class REPROLOGRUNTIME_API UReprologSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override;

	/** Input Actions to record. Actions that are not in this list are not recorded. */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TArray<TSoftObjectPtr<UInputAction>> RecordedInputActions;

	/** Key that saves a bug bookmark while the game is running. */
	UPROPERTY(Config, EditAnywhere, Category = "Bug Bookmarks")
	FKey BookmarkKey = EKeys::F6;

	/** Log when a controller possesses or unpossesses a pawn. */
	UPROPERTY(Config, EditAnywhere, Category = "Event Log")
	bool bLogPossession = true;

	/** Log when a player's pawn is destroyed. */
	UPROPERTY(Config, EditAnywhere, Category = "Event Log")
	bool bLogDeath = true;

	/** Log damage taken by a player's pawn. */
	UPROPERTY(Config, EditAnywhere, Category = "Event Log")
	bool bLogDamage = true;

	/** Log map changes. */
	UPROPERTY(Config, EditAnywhere, Category = "Event Log")
	bool bLogMapChange = true;

	/** Log when a widget is added to or removed from the screen. */
	UPROPERTY(Config, EditAnywhere, Category = "Event Log")
	bool bLogWidgets = true;

	/** Log when a save game is written or loaded. */
	UPROPERTY(Config, EditAnywhere, Category = "Event Log", meta = (DisplayName = "Log Save and Load"))
	bool bLogSaveLoad = true;

	/** Log garbage collection. */
	UPROPERTY(Config, EditAnywhere, Category = "Event Log")
	bool bLogGarbageCollection = true;

	/** Log frames that take at least Hitch Threshold. */
	UPROPERTY(Config, EditAnywhere, Category = "Event Log")
	bool bLogHitches = true;

	/** A frame that takes at least this long counts as a hitch. */
	UPROPERTY(Config, EditAnywhere, Category = "Event Log", meta = (ClampMin = "1", UIMin = "16", UIMax = "500", Units = "ms", EditCondition = "bLogHitches"))
	float HitchThresholdMs = 100.0f;

	/**
	 * Off: Reprolog Event and Context nodes are removed from cooked Blueprints, so packaged builds record nothing from them.
	 * On: the nodes stay in cooked Blueprints and work in packaged Development builds. In Shipping builds they do nothing,
	 * but the event names stay in the packaged content. Cook again after changing this.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Packaging")
	bool bKeepNodesInCookedBuilds = false;
};
