// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologPlayFrom.h"

#include "Editor.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "ReprologBookmark.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologPlayFromTest, "Reprolog.PlayFrom", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologPlayFromTest::RunTest(const FString& Parameters)
{
	const auto Check = [this](const FVector& Location, const FRotator& View)
	{
		const UWorld* World = GEditor->PlayWorld;
		const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		if (TestTrue(TEXT("Game is running"), Player && Player->GetPawn()))
		{
			AddInfo(FString::Printf(TEXT("Pawn %s, view %s"), *Player->GetPawn()->GetActorLocation().ToString(), *Player->GetControlRotation().ToString()));
			TestTrue(TEXT("Pawn location"), Player->GetPawn()->GetActorLocation().Equals(Location, 0.1));
			TestTrue(TEXT("View"), Player->GetControlRotation().Equals(View, 0.1));
			TestFalse(TEXT("Not started twice"), ReprologPlayFrom::Start(ReprologPlayFrom::FPlace()));
		}
		return true;
	};
	// A slow computer can spend the whole wait on one frame. The view is set in the frame after the player appears.
	const auto WaitForFrames = []
	{
		ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.5f));
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Frames = 0]() mutable { return ++Frames > 3; }));
	};
	FAutomationEditorCommonUtils::CreateNewMap();

	// Opens the bookmark's map.
	FReprologBookmark Bookmark;
	Bookmark.Map = TEXT("/Engine/Maps/Templates/Template_Default");
	Bookmark.PawnClass = TEXT("/Script/Engine.DefaultPawn");
	Bookmark.PawnLocation = FVector(300.0, -200.0, 500.0);
	Bookmark.CameraLocation = FVector(0.0, 0.0, 900.0);
	Bookmark.CameraRotation = FRotator(-30.0, 120.0, 0.0);
	TestTrue(TEXT("Start from a bookmark"), ReprologPlayFrom::Start(Bookmark));
	TestEqual(TEXT("Map"), GEditor->GetEditorWorldContext().World()->GetOutermost()->GetName(), Bookmark.Map);
	WaitForFrames();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Bookmark] { return Check(Bookmark.PawnLocation, Bookmark.CameraRotation); }));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));

	// Stays in the open map.
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]
	{
		ReprologPlayFrom::FPlace Place;
		Place.Location = FVector(-400.0, 250.0, 600.0);
		Place.View = FRotator(-10.0, 45.0, 0.0);
		TestTrue(TEXT("Start from a place"), ReprologPlayFrom::Start(Place));
		return true;
	}));
	WaitForFrames();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check] { return Check(FVector(-400.0, 250.0, 600.0), FRotator(-10.0, 45.0, 0.0)); }));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

#endif
