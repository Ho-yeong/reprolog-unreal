// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "ReprologEditorSettings.generated.h"

/** Editor Preferences > Plugins > Reprolog. Saved for this user only, not with the project. */
UCLASS(Config = EditorPerProjectUserSettings, meta = (DisplayName = "Reprolog"))
class REPROLOGEDITOR_API UReprologEditorSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetContainerName() const override;
	virtual FName GetCategoryName() const override;

	/**
	 * Record the names of the keys, mouse buttons and gamepad buttons you press in Play In Editor, such as W or SpaceBar, while the Reprolog app is running.
	 * Only while the game viewport itself has the keyboard focus. Nothing is recorded while a widget, such as a text box, or the console has it.
	 * Leave this off if your game reads typed text directly from key presses, without a text box.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	bool bRecordKeyNames = false;

	/**
	 * Play from Here also puts the bookmark's player values back, such as Health, and calls ReprologRestore in your game.
	 * Only in the game that has authority: a single player game or the server. Text values are never stored, so they are not restored.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Bookmarks")
	bool bRestoreValues = false;

	/** For the notices that show while key names are recorded. Saves the setting. */
	static void TurnOffKeyNames();
};
