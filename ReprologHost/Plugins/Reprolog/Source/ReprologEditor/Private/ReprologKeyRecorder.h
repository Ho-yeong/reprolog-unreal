// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "UObject/WeakObjectPtr.h"

class FReprologWriter;
class FSlateApplication;
class IInputProcessor;

/**
 * Writes the names of pressed keys and buttons in Play In Editor, when the user turned this on in the editor preferences.
 * Receives the keys of this application only, never those of other programs. Characters are never read. Game thread only.
 */
class FReprologKeyRecorder final
{
public:
	explicit FReprologKeyRecorder(FReprologWriter& InWriter);
	~FReprologKeyRecorder();

	FReprologKeyRecorder(const FReprologKeyRecorder&) = delete;
	FReprologKeyRecorder& operator=(const FReprologKeyRecorder&) = delete;

	void OnPressed(FSlateApplication& Slate, const FKey& Key, uint32 User);
	void OnReleased(const FKey& Key, uint32 User);

	/** Ends the keys that are held when the focus leaves the game. Their release may never arrive here. */
	void Tick(FSlateApplication& Slate);

private:
	struct FHeldKey
	{
		FKey Key;
		uint32 User;
		TWeakObjectPtr<UWorld> World;
	};

	void Write(const FHeldKey& Held, const TCHAR* Event) const;
	void ShowNotice(bool bIsSimulating);

	FReprologWriter& Writer;
	TArray<FHeldKey> HeldKeys;
	TSharedPtr<IInputProcessor> Listener;
	FDelegateHandle PlayHandle;
	bool bNoticeShown = false;
};
