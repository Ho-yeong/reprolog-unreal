// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologScriptListener.h"

#include "UObject/Class.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

UReprologScriptListener* UReprologScriptListener::Listen(UObject* Outer, const TCHAR* ClassPath, const TCHAR* FactoryName, const TCHAR* DelegateName, TFunctionRef<bool(const UFunction&, uint8*)> SetParams, FHandler InHandler)
{
	UClass* Class = FindObject<UClass>(nullptr, ClassPath);
	UFunction* Factory = Class ? Class->FindFunctionByName(FactoryName) : nullptr;
	const FMulticastDelegateProperty* Delegate = Class ? FindFProperty<FMulticastDelegateProperty>(Class, DelegateName) : nullptr;
	const FObjectProperty* Return = Factory ? CastField<FObjectProperty>(Factory->GetReturnProperty()) : nullptr;
	if (!Delegate || !Return)
	{
		return nullptr;
	}
	FStructOnScope Params(Factory);
	if (!SetParams(*Factory, Params.GetStructMemory()))
	{
		return nullptr;
	}
	Class->GetDefaultObject()->ProcessEvent(Factory, Params.GetStructMemory());
	UCancellableAsyncAction* NewAction = Cast<UCancellableAsyncAction>(Return->GetObjectPropertyValue_InContainer(Params.GetStructMemory()));
	if (!NewAction)
	{
		return nullptr;
	}

	UReprologScriptListener* Listener = NewObject<UReprologScriptListener>(Outer);
	Listener->Action = NewAction;
	Listener->Signature = Delegate->SignatureFunction;
	Listener->Handler = MoveTemp(InHandler);
	FScriptDelegate Binding;
	Binding.BindUFunction(Listener, GET_FUNCTION_NAME_CHECKED(UReprologScriptListener, Receive));
	Delegate->AddDelegate(MoveTemp(Binding), NewAction);
	NewAction->Activate();
	return Listener;
}

void UReprologScriptListener::Cancel()
{
	Handler = nullptr;
	if (Action)
	{
		Action->Cancel();
		Action = nullptr;
	}
}

void UReprologScriptListener::ProcessEvent(UFunction* Function, void* Params)
{
	if (Function && Function->GetFName() == GET_FUNCTION_NAME_CHECKED(UReprologScriptListener, Receive))
	{
		if (Handler && Signature && Params)
		{
			Handler(*Signature, Params);
		}
		return;
	}
	Super::ProcessEvent(Function, Params);
}
