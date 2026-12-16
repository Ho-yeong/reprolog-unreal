// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"
#include "Engine/CancellableAsyncAction.h"
#include "UObject/Object.h"

#include "ReprologScriptListener.generated.h"

/**
 * Starts a Blueprint async action found by name and receives its events.
 * This reaches a plugin that a project may not have turned on, without depending on it.
 */
UCLASS(Transient)
class UReprologScriptListener : public UObject
{
	GENERATED_BODY()

public:
	/** Reads an event's parameters. Signature describes the memory that Params points to. */
	using FHandler = TFunction<void(const UFunction& Signature, void* Params)>;

	/**
	 * Calls the static factory function and binds its multicast delegate. Parameters that SetParams leaves alone keep their zero value.
	 * Returns null when the function, the delegate or the action does not exist.
	 */
	static UReprologScriptListener* Listen(UObject* Outer, const TCHAR* ClassPath, const TCHAR* FactoryName, const TCHAR* DelegateName, TFunctionRef<bool(const UFunction&, uint8*)> SetParams, FHandler Handler);

	void Cancel();

	virtual void ProcessEvent(UFunction* Function, void* Params) override;

private:
	/** Only its name is used. ProcessEvent takes the call, because the parameter types are not known here. */
	UFUNCTION()
	void Receive() {}

	UPROPERTY()
	TObjectPtr<UCancellableAsyncAction> Action;

	UPROPERTY()
	TObjectPtr<const UFunction> Signature;

	FHandler Handler;
};
