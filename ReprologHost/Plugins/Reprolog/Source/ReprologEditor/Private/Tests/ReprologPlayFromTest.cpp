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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologParseBugItGoTest, "Reprolog.ParseBugItGo", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologParseBugItGoTest::RunTest(const FString& Parameters)
{
	ReprologPlayFrom::FPlace Place;
	FReprologBookmark Bookmark;
	Bookmark.PawnClass = TEXT("Pawn");
	Bookmark.PawnLocation = FVector(1096.863927, -1363.338614, 92.012604);
	Bookmark.CameraRotation = FRotator(-32.2, 52.15, 0.0);
	TestTrue(TEXT("A bookmark's own line"), ReprologPlayFrom::ParseBugItGo(Bookmark.GetBugItGo(), Place));
	TestTrue(TEXT("Location"), Place.Location.Equals(Bookmark.PawnLocation, 0.001));
	TestTrue(TEXT("View"), Place.View.Equals(Bookmark.CameraRotation, 0.001));

	TestTrue(TEXT("Inside a chat message"), ReprologPlayFrom::ParseBugItGo(TEXT("see here: `bugitgo 1 2 3 4 5 6` thanks, 7"), Place));
	TestTrue(TEXT("Inside a chat message, values"), Place.Location.Equals(FVector(1.0, 2.0, 3.0)) && Place.View.Equals(FRotator(4.0, 5.0, 6.0)));
	TestTrue(TEXT("Commas, no rotation"), ReprologPlayFrom::ParseBugItGo(TEXT("BugItGo -1.5, +2, .5"), Place));
	TestTrue(TEXT("Commas, no rotation, values"), Place.Location.Equals(FVector(-1.5, 2.0, 0.5)) && Place.View.IsZero());

	for (const TCHAR* Bad : { TEXT(""), TEXT("1 2 3"), TEXT("BugItGo"), TEXT("BugItGo 1 2"), TEXT("BugItGo 1 2 3 4"), TEXT("BugItGo x y z"), TEXT("BugItGo nan 1 2"), TEXT("BugItGo 1 2 999999999999999999") })
	{
		TestFalse(Bad, ReprologPlayFrom::ParseBugItGo(Bad, Place));
	}
	return true;
}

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
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, Bookmark] { return Check(Bookmark.PawnLocation, Bookmark.CameraRotation); }));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));

	// Stays in the open map.
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]
	{
		ReprologPlayFrom::FPlace Place;
		TestTrue(TEXT("Parse"), ReprologPlayFrom::ParseBugItGo(TEXT("BugItGo -400 250 600 -10 45 0"), Place));
		TestTrue(TEXT("Start from a line"), ReprologPlayFrom::Start(Place));
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check] { return Check(FVector(-400.0, 250.0, 600.0), FRotator(-10.0, 45.0, 0.0)); }));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

#endif
