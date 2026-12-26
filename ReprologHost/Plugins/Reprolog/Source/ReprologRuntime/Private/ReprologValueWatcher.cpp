// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologValueWatcher.h"

#include "Components/ActorComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformTime.h"
#include "ReprologLog.h"
#include "ReprologProfile.h"
#include "ReprologScriptListener.h"
#include "ReprologSettings.h"
#include "ReprologValues.h"
#include "ReprologWorldFields.h"
#include "ReprologWriter.h"
#include "UObject/Class.h"
#include "UObject/FieldPathProperty.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
	using ReprologValues::DecimalToText;

	FString ReadValue(const FProperty& Property, const void* Container)
	{
		return ReprologValues::Read(Property, Container);
	}

	constexpr float PollSeconds = 0.1f;
	constexpr int32 TicksPerRescan = 10;

	// A value that changes more often than this in a second is written once a second. Values that are read by polling never reach it.
	constexpr int32 FrequentChanges = 10;
	constexpr double PendingSeconds = 1.0;

	const TCHAR* const AbilitySystemClass = TEXT("/Script/GameplayAbilities.AbilitySystemComponent");
	const TCHAR* const AttributeSetClass = TEXT("/Script/GameplayAbilities.AttributeSet");
	const TCHAR* const AbilityLibraryClass = TEXT("/Script/GameplayAbilities.AbilitySystemBlueprintLibrary");

	FString DescribeOwner(const APawn& Pawn, const UObject& Owner)
	{
		return &Owner == &Pawn ? Pawn.GetName() : Pawn.GetName() + TEXT(".") + Owner.GetName();
	}

	AActor* ReadActor(const UFunction& Function, const TCHAR* Name, const void* Params)
	{
		const FObjectProperty* Property = FindFProperty<FObjectProperty>(&Function, Name);
		return Property ? Cast<AActor>(Property->GetObjectPropertyValue_InContainer(Params)) : nullptr;
	}

	// Calls a one parameter function of the ability system's Blueprint library. Result receives the function and its memory.
	void CallLibrary(const TCHAR* Name, const FProperty& ArgumentType, const void* Argument, TFunctionRef<void(const FProperty&, const void*)> Result)
	{
		UClass* Library = FindObject<UClass>(nullptr, AbilityLibraryClass);
		UFunction* Function = Library ? Library->FindFunctionByName(Name) : nullptr;
		const FProperty* Return = Function ? Function->GetReturnProperty() : nullptr;
		const FProperty* Parameter = Function ? CastField<FProperty>(Function->ChildProperties) : nullptr;
		if (Return && Parameter && Parameter != Return && Parameter->SameType(&ArgumentType))
		{
			FStructOnScope Params(Function);
			Parameter->CopyCompleteValue(Parameter->ContainerPtrToValuePtr<void>(Params.GetStructMemory()), Argument);
			Library->GetDefaultObject()->ProcessEvent(Function, Params.GetStructMemory());
			Result(*Return, Return->ContainerPtrToValuePtr<void>(Params.GetStructMemory()));
		}
	}

	bool IsActiveHandle(const FProperty& Property, const void* Address)
	{
		const FStructProperty* Struct = CastField<FStructProperty>(&Property);
		if (!Struct)
		{
			return false;
		}
		// UE 5.9 and later. The old Handle property is still there, but is never set.
		if (const FUInt32Property* Value = FindFProperty<FUInt32Property>(Struct->Struct, TEXT("HandleValue")))
		{
			return Value->GetPropertyValue_InContainer(Address) != 0;
		}
		const FIntProperty* Value = FindFProperty<FIntProperty>(Struct->Struct, TEXT("Handle"));
		return Value && Value->GetPropertyValue_InContainer(Address) != INDEX_NONE;
	}

	FString ReadObjectName(const FProperty& Property, const void* Address)
	{
		const FObjectPropertyBase* Object = CastField<FObjectPropertyBase>(&Property);
		return GetNameSafe(Object ? Object->GetObjectPropertyValue(Address) : nullptr);
	}
}

void UReprologValueWatcher::Start()
{
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UReprologValueWatcher::Tick), PollSeconds);
	// There is no tick after this when the game quits.
	FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &UReprologValueWatcher::OnWorldTearDown);
}

void UReprologValueWatcher::Stop()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	FWorldDelegates::OnWorldBeginTearDown.RemoveAll(this);
	Reset();
}

void UReprologValueWatcher::OnWorldTearDown(UWorld* World)
{
	for (FWatchedValue& Value : Values)
	{
		WritePending(Value);
	}
}

TArray<FReprologBookmarkValue> UReprologValueWatcher::ReadValues(const APawn& Pawn) const
{
	TArray<FReprologBookmarkValue> Result;
	for (const FWatchedValue& Value : Values)
	{
		const UObject* Owner = Value.Owner.Get();
		const FProperty* Property = Owner && Value.Pawn == &Pawn ? Owner->GetClass()->FindPropertyByName(Value.Name) : nullptr;
		if (Property)
		{
			Result.Add({ Value.Name.ToString(), ReadValue(*Property, Owner), DescribeOwner(Pawn, *Owner) });
		}
	}
	return Result;
}

void UReprologValueWatcher::Reset()
{
	for (UReprologScriptListener* Listener : Listeners)
	{
		Listener->Cancel();
	}
	Listeners.Reset();
	Connected.Reset();
	for (FWatchedValue& Value : Values)
	{
		WritePending(Value);
	}
	Values.Reset();
	KnownPawns.Reset();
}

bool UReprologValueWatcher::Tick(float DeltaSeconds)
{
	CSV_SCOPED_TIMING_STAT(Reprolog, Values);
	const UReprologSettings& Settings = *GetDefault<UReprologSettings>();
	TArray<APawn*> Pawns;
	TArray<TWeakObjectPtr<APawn>> WeakPawns;
	if (GEngine && (!Settings.WatchedPlayerValues.IsEmpty() || Settings.bLogGameplayEffects))
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			const UWorld* World = Context.World();
			if (!ReprologWorld::IsRecorded(World) || !World->HasBegunPlay())
			{
				continue;
			}
			for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
			{
				if (APawn* Pawn = It->IsValid() ? (*It)->GetPawn() : nullptr)
				{
					Pawns.Add(Pawn);
					WeakPawns.Add(Pawn);
				}
			}
		}
	}
	if (Pawns.IsEmpty())
	{
		Reset();
		return true;
	}

	// Attribute sets and components can be added after the pawn, so the owners are looked up again once a second.
	const bool bPawnsChanged = KnownPawns != WeakPawns;
	if (bPawnsChanged)
	{
		for (FWatchedValue& Value : Values)
		{
			WritePending(Value);
		}
		// Keeps the last values of pawns that are still played.
		TArray<FWatchedValue> Kept = Values.FilterByPredicate([&Pawns](const FWatchedValue& Value) { return Pawns.Contains(Value.Pawn.Get()); });
		Reset();
		Values = MoveTemp(Kept);
		KnownPawns = MoveTemp(WeakPawns);
	}
	if (--TicksUntilRescan <= 0 || bPawnsChanged)
	{
		TicksUntilRescan = TicksPerRescan;
		Rescan(Pawns);
	}

	const FReprologWriter* Writer = FReprologWriter::Get();
	const bool bListening = Writer && Writer->IsListening();
	const bool bAppStarted = bListening && !bWasListening;
	bWasListening = bListening;
	for (int32 Index = Values.Num() - 1; Index >= 0; --Index)
	{
		FWatchedValue& Value = Values[Index];
		const UObject* Owner = Value.Owner.Get();
		const FProperty* Property = Owner ? Owner->GetClass()->FindPropertyByName(Value.Name) : nullptr;
		if (!Property || !Value.Pawn.IsValid())
		{
			WritePending(Value);
			Values.RemoveAtSwap(Index);
			continue;
		}
		if (Value.PendingChanges > 0 && (bAppStarted || FPlatformTime::Seconds() - Value.PendingSince >= PendingSeconds))
		{
			WritePending(Value);
		}
		if (bAppStarted && !Value.Last.IsEmpty())
		{
			FReprologWriter::Get()->AddEvent(EReprologEventKind::Engine, [&Value, Owner](FReprologJsonWriter& Json)
			{
				Json.WriteValue(TEXT("type"), TEXT("value_current"));
				ReprologWorld::WriteFields(Json, *Value.Pawn->GetWorld());
				Json.WriteValue(TEXT("name"), Value.Name.ToString());
				Json.WriteValue(TEXT("value"), Value.Last);
				Json.WriteValue(TEXT("owner"), DescribeOwner(*Value.Pawn, *Owner));
				Json.WriteValue(TEXT("frame"), static_cast<int64>(GFrameCounter));
			});
		}
		OnValue(Value, ReadValue(*Property, Owner));
	}
	return true;
}

void UReprologValueWatcher::Rescan(const TArray<APawn*>& Pawns)
{
	const UClass* AbilitySystemType = FindObject<UClass>(nullptr, AbilitySystemClass);
	const UClass* AttributeSetType = FindObject<UClass>(nullptr, AttributeSetClass);
	for (APawn* Pawn : Pawns)
	{
		AActor* const Actors[] = { Pawn, Pawn->GetController(), Pawn->GetPlayerState() };
		for (AActor* Actor : Actors)
		{
			if (!Actor)
			{
				continue;
			}
			AddValues(*Pawn, *Actor, nullptr);
			TInlineComponentArray<UActorComponent*> Components(Actor);
			for (UActorComponent* Component : Components)
			{
				AddValues(*Pawn, *Component, nullptr);
				const FArrayProperty* Sets = AbilitySystemType && Component->IsA(AbilitySystemType) ? FindFProperty<FArrayProperty>(AbilitySystemType, TEXT("SpawnedAttributes")) : nullptr;
				const FObjectPropertyBase* SetProperty = Sets ? CastField<FObjectPropertyBase>(Sets->Inner) : nullptr;
				if (!SetProperty)
				{
					continue;
				}
				FScriptArrayHelper_InContainer Array(Sets, Component);
				for (int32 Index = 0; Index < Array.Num(); ++Index)
				{
					UObject* Set = SetProperty->GetObjectPropertyValue(Array.GetRawPtr(Index));
					if (Set && AttributeSetType && Set->IsA(AttributeSetType))
					{
						AddValues(*Pawn, *Set, Component);
					}
				}
				if (GetDefault<UReprologSettings>()->bLogGameplayEffects)
				{
					ListenToEffects(*Pawn, *Component);
				}
			}
		}
	}
}

void UReprologValueWatcher::AddValues(APawn& Pawn, UObject& Owner, UActorComponent* AbilitySystem)
{
	for (const FName Name : GetDefault<UReprologSettings>()->WatchedPlayerValues)
	{
		FProperty* Property = Name.IsNone() ? nullptr : Owner.GetClass()->FindPropertyByName(Name);
		if (!Property || ReadValue(*Property, &Owner).IsEmpty())
		{
			continue;
		}
		if (!Values.ContainsByPredicate([&Owner, Name](const FWatchedValue& Value) { return Value.Owner == &Owner && Value.Name == Name; }))
		{
			FWatchedValue& Value = Values.AddDefaulted_GetRef();
			Value.Pawn = &Pawn;
			Value.Owner = &Owner;
			Value.Name = Name;
		}
		if (AbilitySystem)
		{
			ListenToAttribute(Pawn, Owner, *Property, *AbilitySystem);
		}
	}
}

void UReprologValueWatcher::ListenToAttribute(APawn& Pawn, UObject& AttributeSet, FProperty& Property, UActorComponent& AbilitySystem)
{
	bool bAlreadyConnected = false;
	Connected.Add({ &AttributeSet, Property.GetFName() }, &bAlreadyConnected);
	if (bAlreadyConnected)
	{
		return;
	}
	UReprologScriptListener* Listener = UReprologScriptListener::Listen(this, TEXT("/Script/GameplayAbilities.AbilityAsync_WaitAttributeChanged"), TEXT("WaitForAttributeChanged"), TEXT("Changed"),
		[&AbilitySystem, &Property](const UFunction& Function, uint8* Params)
		{
			const FObjectProperty* Target = FindFProperty<FObjectProperty>(&Function, TEXT("TargetActor"));
			const FStructProperty* Attribute = FindFProperty<FStructProperty>(&Function, TEXT("Attribute"));
			const FFieldPathProperty* Path = Attribute ? FindFProperty<FFieldPathProperty>(Attribute->Struct, TEXT("Attribute")) : nullptr;
			if (!Target || !Path)
			{
				return false;
			}
			Target->SetObjectPropertyValue_InContainer(Params, AbilitySystem.GetOwner());
			void* AttributeValue = Attribute->ContainerPtrToValuePtr<void>(Params);
			*Path->ContainerPtrToValuePtr<FFieldPath>(AttributeValue) = FFieldPath(&Property);
			if (const FObjectProperty* OwnerProperty = FindFProperty<FObjectProperty>(Attribute->Struct, TEXT("AttributeOwner")))
			{
				OwnerProperty->SetObjectPropertyValue_InContainer(AttributeValue, Property.GetOwnerStruct());
			}
			if (const FStrProperty* NameProperty = FindFProperty<FStrProperty>(Attribute->Struct, TEXT("AttributeName")))
			{
				NameProperty->SetPropertyValue_InContainer(AttributeValue, Property.GetName());
			}
			return true;
		},
		[this, WeakSet = TWeakObjectPtr<UObject>(&AttributeSet), Name = Property.GetFName()](const UFunction& Signature, void* Params)
		{
			CSV_SCOPED_TIMING_STAT(Reprolog, Values);
			const FFloatProperty* NewValue = FindFProperty<FFloatProperty>(&Signature, TEXT("NewValue"));
			FWatchedValue* Value = Values.FindByPredicate([&WeakSet, Name](const FWatchedValue& Item) { return Item.Owner == WeakSet && Item.Name == Name; });
			if (NewValue && Value)
			{
				OnValue(*Value, DecimalToText(NewValue->GetPropertyValue_InContainer(Params)));
			}
		});
	if (Listener)
	{
		Listeners.Add(Listener);
	}
}

void UReprologValueWatcher::ListenToEffects(APawn& Pawn, UActorComponent& AbilitySystem)
{
	bool bAlreadyConnected = false;
	Connected.Add({ &AbilitySystem, NAME_None }, &bAlreadyConnected);
	if (bAlreadyConnected)
	{
		return;
	}
	UReprologScriptListener* Listener = UReprologScriptListener::Listen(this, TEXT("/Script/GameplayAbilities.AbilityAsync_WaitGameplayEffectApplied"), TEXT("WaitGameplayEffectAppliedToActor"), TEXT("OnApplied"),
		[&AbilitySystem](const UFunction& Function, uint8* Params)
		{
			const FObjectProperty* Target = FindFProperty<FObjectProperty>(&Function, TEXT("TargetActor"));
			if (Target)
			{
				Target->SetObjectPropertyValue_InContainer(Params, AbilitySystem.GetOwner());
			}
			return Target != nullptr;
		},
		[WeakPawn = TWeakObjectPtr<APawn>(&Pawn)](const UFunction& Signature, void* Params)
		{
			const FProperty* Spec = Signature.FindPropertyByName(TEXT("SpecHandle"));
			const FProperty* Active = Signature.FindPropertyByName(TEXT("ActiveHandle"));
			if (!WeakPawn.IsValid() || !Spec || !Active)
			{
				return;
			}
			FString Instigator = TEXT("None");
			FString Causer = TEXT("None");
			FString Effect = TEXT("None");
			CallLibrary(TEXT("GetEffectContext"), *Spec, Spec->ContainerPtrToValuePtr<void>(Params), [&Instigator, &Causer](const FProperty& Type, const void* Context)
			{
				CallLibrary(TEXT("EffectContextGetInstigatorActor"), Type, Context, [&Instigator](const FProperty& Actor, const void* Address) { Instigator = ReadObjectName(Actor, Address); });
				CallLibrary(TEXT("EffectContextGetEffectCauser"), Type, Context, [&Causer](const FProperty& Actor, const void* Address) { Causer = ReadObjectName(Actor, Address); });
			});
			// Only effects with a duration stay active, so instant effects have no name here. Asking for it would log an error.
			if (IsActiveHandle(*Active, Active->ContainerPtrToValuePtr<void>(Params)))
			{
				CallLibrary(TEXT("GetGameplayEffectFromActiveEffectHandle"), *Active, Active->ContainerPtrToValuePtr<void>(Params), [&Effect](const FProperty& Type, const void* Address) { Effect = ReadObjectName(Type, Address); });
			}
			Effect.RemoveFromStart(TEXT("Default__"));

			UE_LOG(LogReprolog, Log, TEXT("Gameplay effect: %s on %s, causer %s, instigator %s"), Effect == TEXT("None") ? TEXT("instant") : *Effect, *WeakPawn->GetName(), *Causer, *Instigator);
			if (FReprologWriter* Writer = FReprologWriter::Get())
			{
				Writer->AddEvent(EReprologEventKind::Engine, [&](FReprologJsonWriter& Json)
				{
					Json.WriteValue(TEXT("type"), TEXT("gameplay_effect"));
					Json.WriteValue(TEXT("effect"), Effect);
					Json.WriteValue(TEXT("target"), WeakPawn->GetName());
					Json.WriteValue(TEXT("causer"), Causer);
					Json.WriteValue(TEXT("instigator"), Instigator);
					Json.WriteValue(TEXT("frame"), static_cast<int64>(GFrameCounter));
				});
			}
		});
	if (Listener)
	{
		Listeners.Add(Listener);
	}
}

void UReprologValueWatcher::OnValue(FWatchedValue& Value, const FString& NewText)
{
	if (NewText.IsEmpty() || NewText == Value.Last || !Value.Pawn.IsValid() || !Value.Owner.IsValid())
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (IsSmallFrequentChange(Value, NewText, Now))
	{
		if (Value.PendingChanges++ == 0)
		{
			Value.PendingSince = Now;
			Value.PendingOld = Value.Last;
			Value.PendingOwner = DescribeOwner(*Value.Pawn, *Value.Owner);
		}
		Value.Last = NewText;
		return;
	}
	WritePending(Value);
	const FString Old = MoveTemp(Value.Last);
	Value.Last = NewText;
	Write(Value, Old, DescribeOwner(*Value.Pawn, *Value.Owner), 1);
}

bool UReprologValueWatcher::IsSmallFrequentChange(FWatchedValue& Value, const FString& NewText, double Now)
{
	if (!Value.Last.IsNumeric() || !NewText.IsNumeric())
	{
		return false;
	}
	const double Step = FMath::Abs(FCString::Atod(*NewText) - FCString::Atod(*Value.Last));
	if (Now - Value.WindowStart >= PendingSeconds)
	{
		Value.bFrequent = Value.WindowChanges > FrequentChanges && Now - Value.WindowStart < 2.0 * PendingSeconds;
		Value.PreviousStep = Value.bFrequent ? Value.WindowStep : Step;
		Value.WindowStart = Now;
		Value.WindowChanges = 0;
		Value.WindowStep = Step;
	}
	// The smallest step shows the size of a tick. A hit in between is larger and is written on its own.
	const double TickStep = FMath::Min(Value.PreviousStep, Value.WindowStep);
	Value.WindowStep = FMath::Min(Value.WindowStep, Step);
	Value.bFrequent |= ++Value.WindowChanges > FrequentChanges;
	// Values have two decimals, so equal steps can differ by 0.01.
	return Value.bFrequent && Step <= 2.0 * TickStep + 0.011;
}

void UReprologValueWatcher::WritePending(FWatchedValue& Value)
{
	// A value that regenerates at its maximum goes up and back all the time. It did not change in the end.
	if (Value.PendingChanges > 0 && Value.PendingOld != Value.Last)
	{
		Write(Value, Value.PendingOld, Value.PendingOwner, Value.PendingChanges);
	}
	Value.PendingChanges = 0;
}

void UReprologValueWatcher::Write(const FWatchedValue& Value, const FString& Old, const FString& Owner, int32 Changes)
{
	if (Old.IsEmpty())
	{
		UE_LOG(LogReprolog, Log, TEXT("Value: %s = %s (%s)"), *Value.Name.ToString(), *Value.Last, *Owner);
	}
	else if (Changes == 1)
	{
		UE_LOG(LogReprolog, Log, TEXT("Value: %s %s -> %s (%s)"), *Value.Name.ToString(), *Old, *Value.Last, *Owner);
	}
	else
	{
		UE_LOG(LogReprolog, Log, TEXT("Value: %s %s -> %s (%s), %d changes"), *Value.Name.ToString(), *Old, *Value.Last, *Owner, Changes);
	}
	if (FReprologWriter* Writer = FReprologWriter::Get())
	{
		Writer->AddEvent(EReprologEventKind::Engine, [&](FReprologJsonWriter& Json)
		{
			Json.WriteValue(TEXT("type"), TEXT("value"));
			if (const APawn* Pawn = Value.Pawn.Get(); Pawn && Pawn->GetWorld())
			{
				ReprologWorld::WriteFields(Json, *Pawn->GetWorld());
			}
			Json.WriteValue(TEXT("name"), Value.Name.ToString());
			Json.WriteValue(TEXT("value"), Value.Last);
			if (!Old.IsEmpty())
			{
				Json.WriteValue(TEXT("old"), Old);
			}
			if (Changes > 1)
			{
				Json.WriteValue(TEXT("changes"), Changes);
			}
			Json.WriteValue(TEXT("owner"), Owner);
			Json.WriteValue(TEXT("frame"), static_cast<int64>(GFrameCounter));
		});
	}
}

FString ReprologValues::DecimalToText(double Value)
{
	return FMath::IsFinite(Value) ? FString::Printf(TEXT("%.2f"), Value) : FString(TEXT("not a number"));
}

FString ReprologValues::Read(const FProperty& Property, const void* Container)
{
	const void* Address = Property.ContainerPtrToValuePtr<void>(Container);
	if (const FBoolProperty* Bool = CastField<FBoolProperty>(&Property))
	{
		return Bool->GetPropertyValue(Address) ? TEXT("true") : TEXT("false");
	}
	if (const FEnumProperty* Enum = CastField<FEnumProperty>(&Property))
	{
		return Enum->GetEnum()->GetNameStringByValue(Enum->GetUnderlyingProperty()->GetSignedIntPropertyValue(Address));
	}
	if (const FNumericProperty* Number = CastField<FNumericProperty>(&Property))
	{
		if (const UEnum* ByteEnum = Number->GetIntPropertyEnum())
		{
			return ByteEnum->GetNameStringByValue(Number->GetSignedIntPropertyValue(Address));
		}
		return Number->IsFloatingPoint() ? DecimalToText(Number->GetFloatingPointPropertyValue(Address)) : Number->GetNumericPropertyValueToString(Address);
	}
	if (const FStructProperty* Struct = CastField<FStructProperty>(&Property))
	{
		// FGameplayAttributeData and structs derived from it.
		const FFloatProperty* Current = FindFProperty<FFloatProperty>(Struct->Struct, TEXT("CurrentValue"));
		return Current ? DecimalToText(Current->GetPropertyValue_InContainer(Address)) : FString();
	}
	return FString();
}
