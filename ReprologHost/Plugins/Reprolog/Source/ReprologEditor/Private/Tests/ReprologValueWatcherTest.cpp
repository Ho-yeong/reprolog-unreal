// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "Components/ActorComponent.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "Misc/OutputDeviceRedirector.h"
#include "ReprologSettings.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	struct FValueTestState final : public FOutputDevice
	{
		TArray<FString> Lines;
		TWeakObjectPtr<APawn> Pawn;
		TArray<FName> SavedNames = GetDefault<UReprologSettings>()->WatchedPlayerValues;
		bool bSavedEffects = GetDefault<UReprologSettings>()->bLogGameplayEffects;

		FValueTestState(TArray<FName> Names, bool bEffects)
		{
			GetMutableDefault<UReprologSettings>()->WatchedPlayerValues = MoveTemp(Names);
			GetMutableDefault<UReprologSettings>()->bLogGameplayEffects = bEffects;
			GLog->AddOutputDevice(this);
		}
		virtual ~FValueTestState() override
		{
			GLog->RemoveOutputDevice(this);
			GetMutableDefault<UReprologSettings>()->WatchedPlayerValues = SavedNames;
			GetMutableDefault<UReprologSettings>()->bLogGameplayEffects = bSavedEffects;
		}
		virtual void Serialize(const TCHAR* Text, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			if (Category == TEXT("LogReprolog") && (FCString::Strncmp(Text, TEXT("Value: "), 7) == 0 || FCString::Strncmp(Text, TEXT("Gameplay effect: "), 17) == 0))
			{
				Lines.Add(Text);
			}
		}
		// The values are read ten times a second, but a frame can take longer than that.
		bool Has(const TCHAR* Part) const
		{
			return Lines.ContainsByPredicate([Part](const FString& Line) { return Line.Contains(Part); });
		}
	};

	bool SetText(void* Container, const UStruct& Type, const TCHAR* Name, const TCHAR* Text)
	{
		const FProperty* Property = Type.FindPropertyByName(Name);
		return Property && Property->ImportText_InContainer(Text, Container, nullptr, PPF_None) != nullptr;
	}

	// The test does not depend on the Gameplay Abilities plugin, so the effect is made and applied by name.
	UClass* MakeEffect(const TCHAR* Name, const TCHAR* Attribute, const TCHAR* Amount, const TCHAR* Duration)
	{
		UClass* Parent = FindObject<UClass>(nullptr, TEXT("/Script/GameplayAbilities.GameplayEffect"));
		UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(Parent, GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), Name), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		UClass* Class = Blueprint->GeneratedClass;
		const FString Modifiers = FString::Printf(TEXT("((Attribute=(Attribute=/Script/GameplayAbilities.AbilitySystemTestAttributeSet:%s),ModifierMagnitude=(ScalableFloatMagnitude=(Value=%s))))"), Attribute, Amount);
		const bool bSet = SetText(Class->GetDefaultObject(), *Class, TEXT("Modifiers"), *Modifiers) && SetText(Class->GetDefaultObject(), *Class, TEXT("DurationPolicy"), Duration);
		return bSet ? Class : nullptr;
	}

	bool ApplyEffect(APawn& Pawn, UClass* Effect)
	{
		UClass* Type = FindObject<UClass>(nullptr, TEXT("/Script/GameplayAbilities.AbilitySystemComponent"));
		UActorComponent* Component = Pawn.FindComponentByClass(Type);
		UFunction* MakeContext = Type->FindFunctionByName(TEXT("MakeEffectContext"));
		UFunction* Apply = Type->FindFunctionByName(TEXT("BP_ApplyGameplayEffectToSelf"));
		if (!Component || !MakeContext || !Apply || !Effect)
		{
			return false;
		}
		FStructOnScope ContextParams(MakeContext);
		Component->ProcessEvent(MakeContext, ContextParams.GetStructMemory());
		FStructOnScope Params(Apply);
		const FProperty* Context = Apply->FindPropertyByName(TEXT("EffectContext"));
		Context->CopyCompleteValue(Context->ContainerPtrToValuePtr<void>(Params.GetStructMemory()), MakeContext->GetReturnProperty()->ContainerPtrToValuePtr<void>(ContextParams.GetStructMemory()));
		FindFProperty<FClassProperty>(Apply, TEXT("GameplayEffectClass"))->SetObjectPropertyValue_InContainer(Params.GetStructMemory(), Effect);
		Component->ProcessEvent(Apply, Params.GetStructMemory());
		return true;
	}

	APawn* PossessNew(UClass* Class, const TCHAR* Name)
	{
		UWorld* World = GEditor->PlayWorld;
		APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Spawn.Name = Name;
		APawn* Pawn = Player ? World->SpawnActor<APawn>(Class, FVector::ZeroVector, FRotator::ZeroRotator, Spawn) : nullptr;
		if (Pawn)
		{
			Player->Possess(Pawn);
		}
		return Pawn;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologValueWatcherTest, "Reprolog.Values", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologValueWatcherTest::RunTest(const FString& Parameters)
{
	// A float and a bool on the pawn, a float on the player state, the player's name (text) and a name that does not exist.
	const TSharedRef<FValueTestState> State = MakeShared<FValueTestState>(TArray<FName>{ TEXT("BaseEyeHeight"), TEXT("bUseControllerRotationPitch"), TEXT("Score"), TEXT("PlayerNamePrivate"), TEXT("NoSuchValue"), NAME_None }, false);
	FAutomationEditorCommonUtils::CreateNewMap();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		State->Lines.Reset();
		State->Pawn = PossessNew(ADefaultPawn::StaticClass(), TEXT("ReprologValuePawn"));
		if (TestTrue(TEXT("Pawn"), State->Pawn.IsValid()))
		{
			State->Pawn->BaseEyeHeight = 100.0f;
		}
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([State] { return State->Has(TEXT("Value: BaseEyeHeight = 100.00 (ReprologValuePawn)")); }, [] { return true; }, 10.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([State]
	{
		if (State->Pawn.IsValid())
		{
			State->Pawn->BaseEyeHeight = 75.0f;
			State->Pawn->bUseControllerRotationPitch = !State->Pawn->bUseControllerRotationPitch;
			State->Pawn->GetPlayerState()->SetScore(3.0f);
			State->Pawn->GetPlayerState()->SetPlayerName(TEXT("SecretName"));
		}
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([State] { return State->Has(TEXT("-> 3.00 (ReprologValuePawn.PlayerState_0)")); }, [] { return true; }, 10.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		for (const FString& Line : State->Lines)
		{
			AddInfo(Line);
			TestFalse(TEXT("Text is never read"), Line.Contains(TEXT("PlayerName")) || Line.Contains(TEXT("Secret")));
		}
		const auto Has = [State](const TCHAR* Part) { return State->Lines.FilterByPredicate([Part](const FString& Line) { return Line.Contains(Part); }).Num(); };
		TestEqual(TEXT("First value"), Has(TEXT("Value: BaseEyeHeight = 100.00 (ReprologValuePawn)")), 1);
		TestEqual(TEXT("Changed value"), Has(TEXT("Value: BaseEyeHeight 100.00 -> 75.00 (ReprologValuePawn)")), 1);
		TestEqual(TEXT("Bool"), Has(TEXT("Value: bUseControllerRotationPitch true -> false")) + Has(TEXT("Value: bUseControllerRotationPitch false -> true")), 1);
		TestEqual(TEXT("Player state"), Has(TEXT("Value: Score 0.00 -> 3.00 (ReprologValuePawn.PlayerState_0)")), 1);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologAbilitySystemTest, "Reprolog.ValuesAbilitySystem", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologAbilitySystemTest::RunTest(const FString& Parameters)
{
	UClass* PawnClass = FindObject<UClass>(nullptr, TEXT("/Script/GameplayAbilities.AbilitySystemTestPawn"));
	if (!PawnClass)
	{
		AddInfo(TEXT("Not run: start the editor with -EnablePlugins=GameplayAbilities"));
		return true;
	}
	const TSharedRef<FValueTestState> State = MakeShared<FValueTestState>(TArray<FName>{ TEXT("Mana"), TEXT("Health") }, true);
	FAutomationEditorCommonUtils::CreateNewMap();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State, PawnClass]
	{
		State->Pawn = PossessNew(PawnClass, TEXT("ReprologAbilityPawn"));
		return TestTrue(TEXT("Pawn"), State->Pawn.IsValid()) || true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([State] { return State->Has(TEXT("Value: Mana = ")); }, [] { return true; }, 10.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		if (State->Pawn.IsValid())
		{
			// Down and up in one frame. Reading the value ten times a second cannot see this.
			TestTrue(TEXT("Hit"), ApplyEffect(*State->Pawn, MakeEffect(TEXT("GE_Hit"), TEXT("Mana"), TEXT("-25.0"), TEXT("Instant"))));
			TestTrue(TEXT("Heal"), ApplyEffect(*State->Pawn, MakeEffect(TEXT("GE_Heal"), TEXT("Mana"), TEXT("25.0"), TEXT("Instant"))));
			TestTrue(TEXT("Curse"), ApplyEffect(*State->Pawn, MakeEffect(TEXT("GE_Curse"), TEXT("Mana"), TEXT("-5.0"), TEXT("Infinite"))));
		}
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		int32 Changes = 0;
		int32 Effects = 0;
		int32 NamedEffects = 0;
		for (const FString& Line : State->Lines)
		{
			AddInfo(Line);
			Changes += Line.StartsWith(TEXT("Value: Mana ")) && Line.Contains(TEXT(" -> ")) ? 1 : 0;
			Effects += Line.StartsWith(TEXT("Gameplay effect: ")) && Line.Contains(TEXT("instigator ReprologAbilityPawn")) ? 1 : 0;
			NamedEffects += Line.StartsWith(TEXT("Gameplay effect: GE_Curse")) ? 1 : 0;
		}
		TestEqual(TEXT("Every change is logged once"), Changes, 3);
		TestEqual(TEXT("Effects with their instigator"), Effects, 3);
		TestEqual(TEXT("Effects with a duration have a name"), NamedEffects, 1);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologFrequentValueTest, "Reprolog.ValuesFrequent", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// Many small changes become one line. A hit in between keeps its own line.
bool FReprologFrequentValueTest::RunTest(const FString& Parameters)
{
	UClass* PawnClass = FindObject<UClass>(nullptr, TEXT("/Script/GameplayAbilities.AbilitySystemTestPawn"));
	if (!PawnClass)
	{
		AddInfo(TEXT("Not run: start the editor with -EnablePlugins=GameplayAbilities"));
		return true;
	}
	const TSharedRef<FValueTestState> State = MakeShared<FValueTestState>(TArray<FName>{ TEXT("Mana") }, false);
	FAutomationEditorCommonUtils::CreateNewMap();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State, PawnClass]
	{
		State->Pawn = PossessNew(PawnClass, TEXT("ReprologFrequentPawn"));
		return TestTrue(TEXT("Pawn"), State->Pawn.IsValid()) || true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([State] { return State->Has(TEXT("Value: Mana = ")); }, [] { return true; }, 10.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		if (State->Pawn.IsValid())
		{
			UClass* Drain = MakeEffect(TEXT("GE_Drain"), TEXT("Mana"), TEXT("-0.5"), TEXT("Instant"));
			UClass* Hit = MakeEffect(TEXT("GE_BigHit"), TEXT("Mana"), TEXT("-25.0"), TEXT("Instant"));
			for (int32 Index = 0; Index < 30; ++Index)
			{
				ApplyEffect(*State->Pawn, Drain);
			}
			ApplyEffect(*State->Pawn, Hit);
			for (int32 Index = 0; Index < 5; ++Index)
			{
				ApplyEffect(*State->Pawn, Drain);
			}
		}
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([State] { return State->Has(TEXT(", 5 changes")); }, [] { return true; }, 10.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		for (const FString& Line : State->Lines)
		{
			AddInfo(Line);
		}
		// The first value, ten single changes, the rest of the drain, the hit, the drain after it.
		TestEqual(TEXT("Lines"), State->Lines.Num(), 14);
		TestTrue(TEXT("Drain"), State->Has(TEXT("Value: Mana 95.00 -> 85.00 (ReprologFrequentPawn.")) && State->Has(TEXT(", 20 changes")));
		TestTrue(TEXT("Hit"), State->Has(TEXT("Value: Mana 85.00 -> 60.00 (ReprologFrequentPawn.")));
		TestTrue(TEXT("Drain after the hit"), State->Has(TEXT("Value: Mana 60.00 -> 57.50 (ReprologFrequentPawn.")) && State->Has(TEXT(", 5 changes")));
		return true;
	}));
	return true;
}

#endif
