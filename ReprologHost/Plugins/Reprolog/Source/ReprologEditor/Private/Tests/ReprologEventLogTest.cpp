// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "AIController.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Components/TextBlock.h"
#include "Editor.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/OutputDeviceRedirector.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const TCHAR* const TestSlot = TEXT("ReprologTest/Slot 1");
	const TCHAR* const EarlySlot = TEXT("ReprologTest/Early");

	struct FEventLogTestState final : public FOutputDevice
	{
		TArray<FString> Lines;
		TWeakObjectPtr<APawn> Pawn;
		TStrongObjectPtr<UTextBlock> Widget;
		FDelegateHandle PlayStartedHandle;

		FEventLogTestState() { GLog->AddOutputDevice(this); }
		virtual ~FEventLogTestState() override { GLog->RemoveOutputDevice(this); }
		virtual void Serialize(const TCHAR* Text, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			if (Category == TEXT("LogReprolog"))
			{
				Lines.Add(Text);
			}
		}

		int32 Count(const TCHAR* Prefix) const
		{
			return Lines.FilterByPredicate([Prefix](const FString& Line) { return Line.StartsWith(Prefix); }).Num();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologEventLogTest, "Reprolog.EventLog", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// Uses the event log of the running module. The Reprolog app is not listening.
bool FReprologEventLogTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FEventLogTestState> State = MakeShared<FEventLogTestState>();
	FAutomationEditorCommonUtils::CreateNewMap();

	// Nothing is logged while no game runs.
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	TestEqual(TEXT("Lines before play"), State->Lines.Num(), 0);

	// A game can save right after it starts. The engine gives file times in whole seconds, so play starts
	// early in a second here and the save is written in the same second.
	State->PlayStartedHandle = FEditorDelegates::PostPIEStarted.AddLambda([this, State = State.ToWeakPtr()](bool)
	{
		TestTrue(TEXT("Early save"), UGameplayStatics::SaveDataToSlot({ 1, 2 }, EarlySlot, 0));
		if (const TSharedPtr<FEventLogTestState> Pinned = State.Pin())
		{
			FEditorDelegates::PostPIEStarted.Remove(Pinned->PlayStartedHandle);
		}
	});
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([] { return FDateTime::UtcNow().GetMillisecond() < 100; }));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		UWorld* World = GEditor->PlayWorld;
		APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		if (!TestNotNull(TEXT("Player"), Player))
		{
			return true;
		}
		TestEqual(TEXT("Map started"), State->Count(TEXT("Map started: /Temp/Untitled")), 1);

		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Spawn.Name = TEXT("ReprologTestPawn");
		APawn* Pawn = World->SpawnActor<ADefaultPawn>(FVector(100.0, 200.0, 300.0), FRotator::ZeroRotator, Spawn);
		State->Pawn = Pawn;
		Player->Possess(Pawn);
		UGameplayStatics::ApplyDamage(Pawn, 12.5f, nullptr, nullptr, nullptr);

		// An AI pawn is not logged.
		Spawn.Name = TEXT("ReprologTestAI");
		APawn* Other = World->SpawnActor<ADefaultPawn>(FVector(900.0, 0.0, 300.0), FRotator::ZeroRotator, Spawn);
		AAIController* AI = World->SpawnActor<AAIController>();
		AI->Possess(Other);
		UGameplayStatics::ApplyDamage(Other, 5.0f, nullptr, nullptr, nullptr);
		Other->Destroy();

		State->Widget.Reset(NewObject<UTextBlock>(World, TEXT("ReprologTestWidget")));
		UGameViewportSubsystem* Viewport = GEngine->GetEngineSubsystem<UGameViewportSubsystem>();
		TestTrue(TEXT("Widget is added"), Viewport->AddWidget(State->Widget.Get(), FGameViewportWidgetSlot()));
		Viewport->RemoveWidget(State->Widget.Get());
		State->Widget.Reset();

		TestTrue(TEXT("Save"), UGameplayStatics::SaveDataToSlot({ 1, 2, 3 }, TestSlot, 0));
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(3.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		TestEqual(TEXT("Save found by the scan"), State->Count(TEXT("Save game written: ReprologTest/Slot 1 (3 bytes)")), 1);
		FPlatformProcess::Sleep(0.3f);
		// The player leaves the pawn first, as many games do at death.
		if (APawn* Pawn = State->Pawn.Get())
		{
			Pawn->GetController()->UnPossess();
			Pawn->Destroy();
		}
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]
	{
		// Written right before the end, so only the last check can find it.
		TestTrue(TEXT("Second save"), UGameplayStatics::SaveDataToSlot({ 1, 2, 3, 4 }, TestSlot, 0));
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		UGameplayStatics::DeleteGameInSlot(TestSlot, 0);
		UGameplayStatics::DeleteGameInSlot(EarlySlot, 0);
		for (const FString& Line : State->Lines)
		{
			AddInfo(Line);
			TestFalse(TEXT("No AI lines"), Line.Contains(TEXT("ReprologTestAI")));
		}
		TestEqual(TEXT("Possessed"), State->Count(TEXT("Possessed: ReprologTestPawn by ")), 1);
		TestEqual(TEXT("Damage"), State->Count(TEXT("Damage: 12.5 to ReprologTestPawn, ")), 1);
		TestEqual(TEXT("All damage"), State->Count(TEXT("Damage: ")), 1);
		TestEqual(TEXT("Widget added"), State->Count(TEXT("Widget added: ReprologTestWidget")), 1);
		TestEqual(TEXT("Widget removed"), State->Count(TEXT("Widget removed: ReprologTestWidget")), 1);
		TestTrue(TEXT("Garbage collection"), State->Count(TEXT("Garbage collection: ")) > 0);
		// The test sleeps for 300 ms. The rest of that frame can take any time.
		TestTrue(TEXT("Hitch"), State->Lines.ContainsByPredicate([](const FString& Line) { return Line.StartsWith(TEXT("Hitch: ")) && FCString::Atof(*Line.Mid(7)) >= 300.0f; }));
		TestEqual(TEXT("Unpossessed"), State->Count(TEXT("Unpossessed: ReprologTestPawn")), 1);
		TestEqual(TEXT("Destroyed"), State->Count(TEXT("Player pawn destroyed: ReprologTestPawn at X=100.00 Y=200.00 Z=300.00")), 1);
		TestEqual(TEXT("Last save"), State->Count(TEXT("Save game written: ReprologTest/Slot 1 (4 bytes)")), 1);
		TestEqual(TEXT("Save right after the start"), State->Count(TEXT("Save game written: ReprologTest/Early (2 bytes)")), 1);
		TestEqual(TEXT("All saves"), State->Count(TEXT("Save game written: ")), 3);
		TestEqual(TEXT("Map ended"), State->Count(TEXT("Map ended: /Temp/Untitled")), 1);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologEventLogNetworkTest, "Reprolog.EventLogNetwork", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// A listen server and one client in the same process.
bool FReprologEventLogNetworkTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FEventLogTestState> State = MakeShared<FEventLogTestState>();
	// An unsaved map cannot be replicated.
	FAutomationEditorCommonUtils::LoadMap(TEXT("/Engine/Maps/Entry"));

	FRequestPlaySessionParams Params;
	Params.EditorPlaySettings = NewObject<ULevelEditorPlaySettings>();
	Params.EditorPlaySettings->SetPlayNetMode(EPlayNetMode::PIE_ListenServer);
	Params.EditorPlaySettings->SetPlayNumberOfClients(2);
	Params.EditorPlaySettings->SetRunUnderOneProcess(true);
	GEditor->RequestPlaySession(Params);

	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([State]
	{
		return State->Lines.ContainsByPredicate([](const FString& Line) { return Line.StartsWith(TEXT("Possessed: ")) && Line.Contains(TEXT("[client 1]")); });
	}, [this] { AddError(TEXT("The client did not get a pawn")); return true; }, 20.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		int32 ClientPossessed = 0;
		int32 ServerPossessed = 0;
		for (const FString& Line : State->Lines)
		{
			AddInfo(Line);
			if (Line.StartsWith(TEXT("Possessed: ")))
			{
				(Line.Contains(TEXT("[client 1]")) ? ClientPossessed : ServerPossessed)++;
			}
		}
		TestEqual(TEXT("Possessed on the client"), ClientPossessed, 1);
		TestEqual(TEXT("Possessed on the server"), ServerPossessed, 2);
		TestEqual(TEXT("Maps started"), State->Count(TEXT("Map started: ")), 2);
		TestEqual(TEXT("Maps ended"), State->Count(TEXT("Map ended: ")), 2);
		return true;
	}));
	return true;
}

#endif
