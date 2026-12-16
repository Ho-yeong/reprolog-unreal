// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/WeakObjectPtr.h"

class APlayerController;
class FReprologWriter;
class UEnhancedInputComponent;
class UInputAction;

/**
 * Writes the state and value of the Input Actions listed in the project settings. Keys and typed text are never read.
 * Binds to the actions of each local player while the app is listening. Game thread only.
 */
class REPROLOGRUNTIME_API FReprologInputRecorder final
{
public:
	explicit FReprologInputRecorder(FReprologWriter& InWriter);
	~FReprologInputRecorder();

	FReprologInputRecorder(const FReprologInputRecorder&) = delete;
	FReprologInputRecorder& operator=(const FReprologInputRecorder&) = delete;

private:
	struct FPlayerBinding
	{
		TWeakObjectPtr<APlayerController> Player;
		TStrongObjectPtr<UEnhancedInputComponent> Component;
	};

	bool Tick(float DeltaSeconds);
	void BindPlayer(APlayerController& Player);
	void BindAction(UEnhancedInputComponent& Component, const APlayerController& Player, const UInputAction& Action) const;
	void UnbindAll();
	void Stop();

	FReprologWriter& Writer;
	TArray<FPlayerBinding> Bindings;
	TSet<FSoftObjectPath> MissingActions;
	FTSTicker::FDelegateHandle TickHandle;
	FDelegateHandle ExitHandle;
};
