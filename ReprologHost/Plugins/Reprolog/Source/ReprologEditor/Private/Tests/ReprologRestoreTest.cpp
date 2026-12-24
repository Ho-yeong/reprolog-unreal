// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologRestore.h"
#include "ReprologRestoreTestPawn.h"

#include "EdGraphSchema_K2.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "K2Node_CustomEvent.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "ReprologEditorSettings.h"
#include "ReprologPlayFrom.h"
#include "ReprologValues.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/ActorComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	APawn* PossessNewPawn(UClass* Class, const TCHAR* Name)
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

	FString ReadValue(UObject& Owner, const TCHAR* Name)
	{
		const FProperty* Property = Owner.GetClass()->FindPropertyByName(Name);
		return Property ? ReprologValues::Read(*Property, &Owner) : FString();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologRestoreTest, "Reprolog.Restore", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologRestoreTest::RunTest(const FString& Parameters)
{
	FAutomationEditorCommonUtils::CreateNewMap();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]
	{
		AReprologRestoreTestPawn* Pawn = Cast<AReprologRestoreTestPawn>(PossessNewPawn(AReprologRestoreTestPawn::StaticClass(), TEXT("ReprologRestorePawn")));
		if (!TestNotNull(TEXT("Pawn"), Pawn) || !TestNotNull(TEXT("Player state"), Pawn->GetPlayerState()))
		{
			return true;
		}
		// Saved from a pawn with another name.
		const FString PlayerState = TEXT("OldPawn_3.") + Pawn->GetPlayerState()->GetName();
		ReprologRestore::FState State;
		State.BookmarkId = TEXT("2026-12-25_10-00-00");
		State.Values = {
			{ TEXT("BaseEyeHeight"), TEXT("42.00"), TEXT("OldPawn_3") },
			{ TEXT("bUseControllerRotationPitch"), TEXT("true"), TEXT("OldPawn_3") },
			{ TEXT("Score"), TEXT("7.00"), PlayerState },
			{ TEXT("PlayerNamePrivate"), TEXT("Secret"), PlayerState },
			{ TEXT("BaseEyeHeight"), TEXT("not a number"), TEXT("OldPawn_3.NoSuchComponent") },
			{ TEXT("NoSuchValue"), TEXT("1"), TEXT("OldPawn_3") },
		};
		State.Contexts.Add(TEXT("Quest"), TEXT("Chapter 2"));

		const ReprologRestore::FResult Result = ReprologRestore::Restore(*Pawn, State);
		TestEqual(TEXT("Restored"), Result.Restored.Num(), 3);
		TestEqual(TEXT("Not restored"), FString::Join(Result.Missing, TEXT(",")), FString(TEXT("PlayerNamePrivate,BaseEyeHeight,NoSuchValue")));
		TestEqual(TEXT("Eye height"), Pawn->BaseEyeHeight, 42.0f);
		TestTrue(TEXT("Bool"), Pawn->bUseControllerRotationPitch);
		TestEqual(TEXT("Player state"), Pawn->GetPlayerState()->GetScore(), 7.0f);
		TestNotEqual(TEXT("Text is never restored"), Pawn->GetPlayerState()->GetPlayerName(), FString(TEXT("Secret")));

		TestTrue(TEXT("The game was called"), Result.Called.Contains(Pawn->GetName()));
		TestEqual(TEXT("Called once"), Pawn->Calls, 1);
		TestEqual(TEXT("Values passed"), Pawn->ReceivedValues.FindRef(TEXT("Score")), FString(TEXT("7.00")));
		TestEqual(TEXT("Contexts as text"), Pawn->ReceivedContexts, FString(TEXT("Quest=Chapter 2\n")));
		TestEqual(TEXT("Bookmark"), Pawn->ReceivedId, State.BookmarkId);

		TestEqual(TEXT("Nothing changed yet"), ReprologRestore::FindChanged(*Pawn, Result.Restored).Num(), 0);
		Pawn->BaseEyeHeight = 10.0f;
		TestEqual(TEXT("A change by the game"), FString::Join(ReprologRestore::FindChanged(*Pawn, Result.Restored), TEXT(",")), FString(TEXT("BaseEyeHeight 42.00 -> 10.00")));
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologRestoreEventTest, "Reprolog.RestoreEvent", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologRestoreEventTest::RunTest(const FString& Parameters)
{
	// A Blueprint custom event with a Map input, as the guide tells games to make it.
	UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(ADefaultPawn::StaticClass(), GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BP_ReprologRestorePawn")), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
	UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(Blueprint);
	UK2Node_CustomEvent* Event = NewObject<UK2Node_CustomEvent>(Graph);
	Event->CustomFunctionName = TEXT("ReprologRestore");
	Graph->AddNode(Event, false, false);
	Event->CreateNewGuid();
	Event->PostPlacedNewNode();
	Event->AllocateDefaultPins();
	FEdGraphPinType Map;
	Map.PinCategory = UEdGraphSchema_K2::PC_String;
	Map.ContainerType = EPinContainerType::Map;
	Map.PinValueType.TerminalCategory = UEdGraphSchema_K2::PC_String;
	Event->CreateUserDefinedPin(TEXT("Values"), Map, EGPD_Output);
	FEdGraphPinType Text;
	Text.PinCategory = UEdGraphSchema_K2::PC_String;
	Event->CreateUserDefinedPin(TEXT("BookmarkId"), Text, EGPD_Output);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	TestTrue(TEXT("Compiles"), Blueprint->Status != BS_Error);
	const UFunction* Function = Blueprint->GeneratedClass->FindFunctionByName(TEXT("ReprologRestore"));
	if (!TestNotNull(TEXT("Event"), Function))
	{
		return true;
	}
	TestNotNull(TEXT("Map input"), CastField<FMapProperty>(Function->FindPropertyByName(TEXT("Values"))));

	UClass* Class = Blueprint->GeneratedClass;
	FAutomationEditorCommonUtils::CreateNewMap();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Class]
	{
		APawn* Pawn = PossessNewPawn(Class, TEXT("ReprologRestoreEventPawn"));
		if (TestNotNull(TEXT("Pawn"), Pawn))
		{
			ReprologRestore::FState State;
			State.Values = { { TEXT("BaseEyeHeight"), TEXT("50.00"), Pawn->GetName() } };
			const ReprologRestore::FResult Result = ReprologRestore::Restore(*Pawn, State);
			TestTrue(TEXT("The Blueprint event was called"), Result.Called.Contains(Pawn->GetName()));
		}
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologRestoreAbilityTest, "Reprolog.RestoreAbilitySystem", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologRestoreAbilityTest::RunTest(const FString& Parameters)
{
	UClass* PawnClass = FindObject<UClass>(nullptr, TEXT("/Script/GameplayAbilities.AbilitySystemTestPawn"));
	if (!PawnClass)
	{
		AddInfo(TEXT("Not run: start the editor with -EnablePlugins=GameplayAbilities"));
		return true;
	}
	FAutomationEditorCommonUtils::CreateNewMap();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, PawnClass]
	{
		APawn* Pawn = PossessNewPawn(PawnClass, TEXT("ReprologRestoreAbilityPawn"));
		UClass* SetClass = FindObject<UClass>(nullptr, TEXT("/Script/GameplayAbilities.AbilitySystemTestAttributeSet"));
		// The attribute set, read the way the plugin reads it, without depending on Gameplay Abilities.
		UObject* Set = nullptr;
		UClass* AbilitySystemClass = FindObject<UClass>(nullptr, TEXT("/Script/GameplayAbilities.AbilitySystemComponent"));
		UActorComponent* AbilitySystem = Pawn && AbilitySystemClass ? Pawn->FindComponentByClass(AbilitySystemClass) : nullptr;
		const FArrayProperty* Sets = AbilitySystem ? FindFProperty<FArrayProperty>(AbilitySystemClass, TEXT("SpawnedAttributes")) : nullptr;
		if (const FObjectPropertyBase* SetProperty = Sets ? CastField<FObjectPropertyBase>(Sets->Inner) : nullptr)
		{
			FScriptArrayHelper_InContainer Array(Sets, AbilitySystem);
			for (int32 Index = 0; Index < Array.Num() && !Set; ++Index)
			{
				UObject* Item = SetProperty->GetObjectPropertyValue(Array.GetRawPtr(Index));
				Set = Item && Item->IsA(SetClass) ? Item : nullptr;
			}
		}
		if (!TestTrue(TEXT("Pawn with an attribute set"), Pawn && Set))
		{
			return true;
		}
		ReprologRestore::FState State;
		State.Values = { { TEXT("Mana"), TEXT("30.00"), TEXT("OldPawn.") + Set->GetName() } };
		const ReprologRestore::FResult Result = ReprologRestore::Restore(*Pawn, State);
		TestEqual(TEXT("Restored"), Result.Restored.Num(), 1);
		TestEqual(TEXT("Mana"), ReadValue(*Set, TEXT("Mana")), FString(TEXT("30.00")));
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologRestoreNetworkTest, "Reprolog.RestoreNetwork", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologRestoreNetworkTest::RunTest(const FString& Parameters)
{
	ULevelEditorPlaySettings* Play = GetMutableDefault<ULevelEditorPlaySettings>();
	EPlayNetMode SavedMode = PIE_Standalone;
	Play->GetPlayNetMode(SavedMode);
	int32 SavedClients = 1;
	Play->GetPlayNumberOfClients(SavedClients);
	bool bSavedOneProcess = true;
	Play->GetRunUnderOneProcess(bSavedOneProcess);
	Play->SetPlayNetMode(PIE_ListenServer);
	Play->SetPlayNumberOfClients(2);
	Play->SetRunUnderOneProcess(true);

	FAutomationEditorCommonUtils::CreateNewMap();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([this]
	{
		APawn* ClientPawn = nullptr;
		APawn* ServerPawn = nullptr;
		for (const FWorldContext& Context : GEditor->GetWorldContexts())
		{
			UWorld* World = Context.WorldType == EWorldType::PIE ? Context.World() : nullptr;
			APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
			APawn* Pawn = Player ? Player->GetPawn() : nullptr;
			(World && World->GetNetMode() == NM_Client ? ClientPawn : ServerPawn) = Pawn ? Pawn : (World && World->GetNetMode() == NM_Client ? ClientPawn : ServerPawn);
		}
		if (!ClientPawn || !ServerPawn)
		{
			return false;
		}
		ReprologRestore::FState State;
		State.Values = { { TEXT("BaseEyeHeight"), TEXT("21.00"), ClientPawn->GetName() } };
		const float Before = ClientPawn->BaseEyeHeight;
		TestEqual(TEXT("Nothing is put on a client"), ReprologRestore::Restore(*ClientPawn, State).Restored.Num(), 0);
		TestEqual(TEXT("Client value unchanged"), ClientPawn->BaseEyeHeight, Before);
		State.Values[0].Owner = ServerPawn->GetName();
		TestEqual(TEXT("The server gets it"), ReprologRestore::Restore(*ServerPawn, State).Restored.Num(), 1);
		return true;
	}, [] { return true; }, 20.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([SavedMode, SavedClients, bSavedOneProcess]
	{
		ULevelEditorPlaySettings* Play = GetMutableDefault<ULevelEditorPlaySettings>();
		Play->SetPlayNetMode(SavedMode);
		Play->SetPlayNumberOfClients(SavedClients);
		Play->SetRunUnderOneProcess(bSavedOneProcess);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologPlayFromRestoreTest, "Reprolog.PlayFromRestore", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologPlayFromRestoreTest::RunTest(const FString& Parameters)
{
	UReprologEditorSettings* Settings = GetMutableDefault<UReprologEditorSettings>();
	const bool bSaved = Settings->bRestoreValues;
	FReprologBookmark Bookmark;
	Bookmark.Map = TEXT("/Engine/Maps/Templates/Template_Default");
	Bookmark.PawnClass = TEXT("/Script/Engine.DefaultPawn");
	Bookmark.PawnLocation = FVector(300.0, -200.0, 500.0);
	Bookmark.CameraRotation = FRotator(-30.0, 120.0, 0.0);
	Bookmark.Values = { { TEXT("BaseEyeHeight"), TEXT("55.00"), TEXT("DefaultPawn_9") } };

	// Off: only the place.
	Settings->bRestoreValues = false;
	TestFalse(TEXT("Off by default in this test"), ReprologPlayFrom::GetPlace(Bookmark).Restore.IsSet());
	Settings->bRestoreValues = true;
	FAutomationEditorCommonUtils::CreateNewMap();
	TestTrue(TEXT("Start"), ReprologPlayFrom::Start(Bookmark));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Frames = 0]() mutable { return ++Frames > 3; }));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]
	{
		const APlayerController* Player = GEditor->PlayWorld ? GEditor->PlayWorld->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (TestNotNull(TEXT("Pawn"), Pawn))
		{
			TestEqual(TEXT("Value put back"), Pawn->BaseEyeHeight, 55.0f);
		}
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([bSaved]
	{
		GetMutableDefault<UReprologEditorSettings>()->bRestoreValues = bSaved;
		return true;
	}));
	return true;
}

#endif
