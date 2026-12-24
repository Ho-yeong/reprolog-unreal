// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologRestore.h"

#include "Components/ActorComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "ReprologLog.h"
#include "ReprologValues.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

namespace
{
	const TCHAR* const AbilitySystemClass = TEXT("/Script/GameplayAbilities.AbilitySystemComponent");
	const TCHAR* const RestoreFunction = TEXT("ReprologRestore");

	// The same places the value log reads: the pawn, its controller and player state, their components and attribute sets.
	TArray<UObject*> GetOwners(APawn& Pawn)
	{
		TArray<UObject*> Result;
		const UClass* AbilitySystemType = FindObject<UClass>(nullptr, AbilitySystemClass);
		AActor* const Actors[] = { &Pawn, Pawn.GetController(), Pawn.GetPlayerState() };
		for (AActor* Actor : Actors)
		{
			if (!Actor)
			{
				continue;
			}
			Result.Add(Actor);
			TInlineComponentArray<UActorComponent*> Components(Actor);
			for (UActorComponent* Component : Components)
			{
				Result.Add(Component);
				const FArrayProperty* Sets = AbilitySystemType && Component->IsA(AbilitySystemType) ? FindFProperty<FArrayProperty>(AbilitySystemType, TEXT("SpawnedAttributes")) : nullptr;
				const FObjectPropertyBase* SetProperty = Sets ? CastField<FObjectPropertyBase>(Sets->Inner) : nullptr;
				if (!SetProperty)
				{
					continue;
				}
				FScriptArrayHelper_InContainer Array(Sets, Component);
				for (int32 Index = 0; Index < Array.Num(); ++Index)
				{
					if (UObject* Set = SetProperty->GetObjectPropertyValue(Array.GetRawPtr(Index)))
					{
						Result.Add(Set);
					}
				}
			}
		}
		return Result;
	}

	// The owner is written as "Pawn" or "Pawn.Component". The pawn can have another name in the new game, so only the part after the dot is compared.
	UObject* FindOwner(APawn& Pawn, const FReprologBookmarkValue& Value, FProperty*& OutProperty)
	{
		FString PawnName, OwnerName;
		const bool bInside = Value.Owner.Split(TEXT("."), &PawnName, &OwnerName);
		for (UObject* Owner : GetOwners(Pawn))
		{
			FProperty* Property = (bInside ? Owner->GetName() == OwnerName : Owner == &Pawn) ? Owner->GetClass()->FindPropertyByName(*Value.Name) : nullptr;
			if (Property && !ReprologValues::Read(*Property, Owner).IsEmpty())
			{
				OutProperty = Property;
				return Owner;
			}
		}
		return nullptr;
	}

	bool ImportText(void* Container, const UStruct& Type, const TCHAR* Name, const FString& Text)
	{
		const FProperty* Property = Type.FindPropertyByName(Name);
		return Property && Property->ImportText_InContainer(*Text, Container, nullptr, PPF_None) != nullptr;
	}

	// An instant effect that overrides the attribute. Goes through the game's rules and change notifications, unlike writing the value.
	// Made by name, so the plugin does not depend on the Gameplay Abilities plugin. Play from Here only runs in the editor.
	bool OverrideAttribute(APawn& Pawn, const UObject& AttributeSet, const FProperty& Attribute, const FString& Value)
	{
		UClass* EffectType = FindObject<UClass>(nullptr, TEXT("/Script/GameplayAbilities.GameplayEffect"));
		UClass* AbilitySystemType = FindObject<UClass>(nullptr, AbilitySystemClass);
		UFunction* MakeContext = AbilitySystemType ? AbilitySystemType->FindFunctionByName(TEXT("MakeEffectContext")) : nullptr;
		UFunction* Apply = AbilitySystemType ? AbilitySystemType->FindFunctionByName(TEXT("BP_ApplyGameplayEffectToSelf")) : nullptr;
		UActorComponent* AbilitySystem = nullptr;
		for (UObject* Owner : GetOwners(Pawn))
		{
			UActorComponent* Component = Cast<UActorComponent>(Owner);
			if (Component && AbilitySystemType && Component->IsA(AbilitySystemType))
			{
				const FArrayProperty* Sets = FindFProperty<FArrayProperty>(AbilitySystemType, TEXT("SpawnedAttributes"));
				const FObjectPropertyBase* SetProperty = Sets ? CastField<FObjectPropertyBase>(Sets->Inner) : nullptr;
				if (!SetProperty)
				{
					continue;
				}
				FScriptArrayHelper_InContainer Array(Sets, Component);
				for (int32 Index = 0; Index < Array.Num() && !AbilitySystem; ++Index)
				{
					AbilitySystem = SetProperty->GetObjectPropertyValue(Array.GetRawPtr(Index)) == &AttributeSet ? Component : nullptr;
				}
			}
		}
		if (!EffectType || !MakeContext || !Apply || !AbilitySystem || !Value.IsNumeric())
		{
			return false;
		}

		UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(EffectType, GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("GE_ReprologRestore")), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		UClass* Effect = Blueprint ? Blueprint->GeneratedClass.Get() : nullptr;
		const FString Path = Attribute.GetOwnerStruct()->GetPathName() + TEXT(":") + Attribute.GetName();
		const FString Modifiers = FString::Printf(TEXT("((Attribute=(Attribute=%s),ModifierOp=Override,ModifierMagnitude=(ScalableFloatMagnitude=(Value=%s))))"), *Path, *Value);
		if (!Effect || !ImportText(Effect->GetDefaultObject(), *Effect, TEXT("Modifiers"), Modifiers) || !ImportText(Effect->GetDefaultObject(), *Effect, TEXT("DurationPolicy"), TEXT("Instant")))
		{
			return false;
		}
		FStructOnScope ContextParams(MakeContext);
		AbilitySystem->ProcessEvent(MakeContext, ContextParams.GetStructMemory());
		FStructOnScope Params(Apply);
		const FProperty* Context = Apply->FindPropertyByName(TEXT("EffectContext"));
		const FClassProperty* EffectClass = FindFProperty<FClassProperty>(Apply, TEXT("GameplayEffectClass"));
		if (!Context || !EffectClass)
		{
			return false;
		}
		Context->CopyCompleteValue(Context->ContainerPtrToValuePtr<void>(Params.GetStructMemory()), MakeContext->GetReturnProperty()->ContainerPtrToValuePtr<void>(ContextParams.GetStructMemory()));
		EffectClass->SetObjectPropertyValue_InContainer(Params.GetStructMemory(), Effect);
		AbilitySystem->ProcessEvent(Apply, Params.GetStructMemory());
		return true;
	}

	bool Put(APawn& Pawn, UObject& Owner, FProperty& Property, const FString& Value)
	{
		void* Address = Property.ContainerPtrToValuePtr<void>(&Owner);
		if (FBoolProperty* Bool = CastField<FBoolProperty>(&Property))
		{
			if (Value != TEXT("true") && Value != TEXT("false"))
			{
				return false;
			}
			Bool->SetPropertyValue(Address, Value == TEXT("true"));
			return true;
		}
		if (FEnumProperty* Enum = CastField<FEnumProperty>(&Property))
		{
			const int64 Number = Enum->GetEnum()->GetValueByNameString(Value);
			if (Number == INDEX_NONE)
			{
				return false;
			}
			Enum->GetUnderlyingProperty()->SetIntPropertyValue(Address, Number);
			return true;
		}
		if (FNumericProperty* Numeric = CastField<FNumericProperty>(&Property))
		{
			if (const UEnum* ByteEnum = Numeric->GetIntPropertyEnum())
			{
				const int64 Number = ByteEnum->GetValueByNameString(Value);
				if (Number == INDEX_NONE)
				{
					return false;
				}
				Numeric->SetIntPropertyValue(Address, Number);
				return true;
			}
			if (!Value.IsNumeric())
			{
				return false;
			}
			Numeric->SetNumericPropertyValueFromString(Address, *Value);
			return true;
		}
		if (CastField<FStructProperty>(&Property))
		{
			return OverrideAttribute(Pawn, Owner, Property, Value);
		}
		return false;
	}

	void FillMap(FProperty& Property, void* Params, const TMap<FString, FString>& Items)
	{
		if (FMapProperty* Map = CastField<FMapProperty>(&Property); Map && CastField<FStrProperty>(Map->KeyProp) && CastField<FStrProperty>(Map->ValueProp))
		{
			FScriptMapHelper Helper(Map, Map->ContainerPtrToValuePtr<void>(Params));
			for (const TPair<FString, FString>& Item : Items)
			{
				const int32 Index = Helper.AddDefaultValue_Invalid_NeedsRehash();
				*reinterpret_cast<FString*>(Helper.GetKeyPtr(Index)) = Item.Key;
				*reinterpret_cast<FString*>(Helper.GetValuePtr(Index)) = Item.Value;
			}
			Helper.Rehash();
		}
		else if (FStrProperty* Text = CastField<FStrProperty>(&Property))
		{
			// One "Name=Value" per line, for games that take a string.
			FString Lines;
			for (const TPair<FString, FString>& Item : Items)
			{
				Lines += Item.Key + TEXT("=") + Item.Value + TEXT("\n");
			}
			Text->SetPropertyValue_InContainer(Params, Lines);
		}
	}

	// Calls ReprologRestore on every object that has it. Only the parameters with a known name and type are filled.
	TArray<FString> CallGame(APawn& Pawn, const ReprologRestore::FState& State)
	{
		TMap<FString, FString> Values;
		for (const FReprologBookmarkValue& Value : State.Values)
		{
			Values.Add(Value.Name, Value.Value);
		}
		UWorld* World = Pawn.GetWorld();
		UObject* const Targets[] = { &Pawn, Pawn.GetController(), Pawn.GetPlayerState(), World->GetAuthGameMode(), World->GetGameState(), World->GetGameInstance() };
		TArray<FString> Called;
		for (UObject* Target : Targets)
		{
			UFunction* Function = Target ? Target->FindFunction(RestoreFunction) : nullptr;
			if (!Function || Function->GetReturnProperty())
			{
				continue;
			}
			FStructOnScope Params(Function);
			for (TFieldIterator<FProperty> It(Function); It && It->HasAnyPropertyFlags(CPF_Parm); ++It)
			{
				if (It->GetFName() == TEXT("Values"))
				{
					FillMap(**It, Params.GetStructMemory(), Values);
				}
				else if (It->GetFName() == TEXT("Contexts"))
				{
					FillMap(**It, Params.GetStructMemory(), State.Contexts);
				}
				else if (It->GetFName() == TEXT("BookmarkId") && CastField<FStrProperty>(*It))
				{
					CastField<FStrProperty>(*It)->SetPropertyValue_InContainer(Params.GetStructMemory(), State.BookmarkId);
				}
			}
			Target->ProcessEvent(Function, Params.GetStructMemory());
			Called.Add(Target->GetName());
		}
		return Called;
	}
}

ReprologRestore::FResult ReprologRestore::Restore(APawn& Pawn, const FState& State)
{
	FResult Result;
	if (!Pawn.HasAuthority() || !Pawn.GetWorld())
	{
		return Result;
	}
	// Limits first, so that a value such as Health is not cut by the old MaxHealth.
	TArray<FReprologBookmarkValue> Values = State.Values;
	Values.StableSort([](const FReprologBookmarkValue& A, const FReprologBookmarkValue& B) { return A.Name.StartsWith(TEXT("Max")) && !B.Name.StartsWith(TEXT("Max")); });
	for (const FReprologBookmarkValue& Value : Values)
	{
		FProperty* Property = nullptr;
		UObject* Owner = FindOwner(Pawn, Value, Property);
		if (Owner && Put(Pawn, *Owner, *Property, Value.Value))
		{
			Result.Restored.Add(Value);
		}
		else
		{
			Result.Missing.Add(Value.Name);
		}
	}
	Result.Called = CallGame(Pawn, State);
	for (const FReprologBookmarkValue& Value : Result.Restored)
	{
		UE_LOG(LogReprolog, Log, TEXT("Restored: %s = %s"), *Value.Name, *Value.Value);
	}
	for (const FString& Name : Result.Missing)
	{
		UE_LOG(LogReprolog, Log, TEXT("Not restored: %s"), *Name);
	}
	for (const FString& Name : Result.Called)
	{
		UE_LOG(LogReprolog, Log, TEXT("Called ReprologRestore on %s"), *Name);
	}
	return Result;
}

TArray<FString> ReprologRestore::FindChanged(APawn& Pawn, const TArray<FReprologBookmarkValue>& Restored)
{
	TArray<FString> Changed;
	for (const FReprologBookmarkValue& Value : Restored)
	{
		FProperty* Property = nullptr;
		UObject* Owner = FindOwner(Pawn, Value, Property);
		const FString Now = Owner ? ReprologValues::Read(*Property, Owner) : FString();
		// Two decimals, so a restored 30 reads back as 30.00.
		const bool bSame = Now == Value.Value || (Now.IsNumeric() && Value.Value.IsNumeric() && FMath::IsNearlyEqual(FCString::Atod(*Now), FCString::Atod(*Value.Value), 0.005));
		if (!bSame)
		{
			Changed.Add(FString::Printf(TEXT("%s %s -> %s"), *Value.Name, *Value.Value, Now.IsEmpty() ? TEXT("(gone)") : *Now));
		}
	}
	return Changed;
}
