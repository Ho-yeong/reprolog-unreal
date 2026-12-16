// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologBookmark.h"

#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ReprologNodeLibrary.h"
#include "ReprologSettings.h"
#include "RHI.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "Widgets/SViewport.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	TSet<FString> FindBookmarks()
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(FReprologBookmark::GetDirectory() / TEXT("*.json")), true, false);
		return TSet<FString>(Files);
	}

	void PressKey(const FKey& Key, const FModifierKeysState& Modifiers = FModifierKeysState(), bool bRepeat = false)
	{
		FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(Key, Modifiers, 0, bRepeat, 0, 0));
		FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(Key, Modifiers, 0, false, 0, 0));
	}

	struct FBookmarkTestState
	{
		TSet<FString> Before = FindBookmarks();
		TArray<FName> SavedNames = GetDefault<UReprologSettings>()->WatchedPlayerValues;
		~FBookmarkTestState() { GetMutableDefault<UReprologSettings>()->WatchedPlayerValues = SavedNames; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologBookmarkFileTest, "Reprolog.BookmarkFile", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologBookmarkFileTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("ReprologBookmarkTest"));
	FReprologBookmark Bookmark;
	Bookmark.Id = TEXT("20261216-120000-001");
	Bookmark.CreatedUtc = FDateTime(2026, 12, 16, 3, 0, 0, 1);
	Bookmark.Cycles = 855087810390ull;
	Bookmark.Map = TEXT("/Game/Maps/Test");
	Bookmark.GameTime = 12.5;
	Bookmark.Frame = 77;
	Bookmark.PawnClass = TEXT("/Script/Engine.DefaultPawn");
	Bookmark.PawnLocation = FVector(1.5, -2.25, 3.0);
	Bookmark.PawnRotation = FRotator(0.0, 90.0, 0.0);
	Bookmark.CameraLocation = FVector(10.0, 20.0, 30.0);
	Bookmark.CameraRotation = FRotator(-15.0, 45.0, 0.0);
	Bookmark.CameraFov = 90.0;
	Bookmark.Values.Add({ TEXT("Health"), TEXT("75.00"), TEXT("BP_Player_C_0") });
	Bookmark.Contexts.Add(TEXT("Quest \"A\""), TEXT("line 1\nline 2"));
	Bookmark.Note = TEXT("quotes \" backslash \\ and é");
	Bookmark.Screenshot = TEXT("20261216-120000-001.png");
	TestTrue(TEXT("Save"), Bookmark.Save(Directory));
	// Saved again, as an edited note would be.
	TestTrue(TEXT("Replace"), Bookmark.Save(Directory));

	FReprologBookmark Loaded;
	const FString File = Directory / Bookmark.Id + TEXT(".json");
	if (TestTrue(TEXT("Load"), FReprologBookmark::Load(File, Loaded)))
	{
		TestEqual(TEXT("Id"), Loaded.Id, Bookmark.Id);
		TestEqual(TEXT("Created"), Loaded.CreatedUtc, Bookmark.CreatedUtc);
		TestEqual(TEXT("Ticks"), Loaded.Cycles, Bookmark.Cycles);
		TestEqual(TEXT("Note"), Loaded.Note, Bookmark.Note);
		TestEqual(TEXT("Pawn"), Loaded.PawnLocation, Bookmark.PawnLocation);
		TestEqual(TEXT("Camera"), Loaded.CameraRotation, Bookmark.CameraRotation);
		TestEqual(TEXT("Context"), Loaded.Contexts.FindRef(TEXT("Quest \"A\"")), FString(TEXT("line 1\nline 2")));
		TestTrue(TEXT("Value"), Loaded.Values.Num() == 1 && Loaded.Values[0].Value == TEXT("75.00"));
		TestEqual(TEXT("BugItGo"), Loaded.GetBugItGo(), FString(TEXT("BugItGo 1.500000 -2.250000 3.000000 -15.000000 45.000000 0.000000")));
	}
	FFileHelper::SaveStringToFile(TEXT("{\"format_v\": 1, \"map\""), *File);
	TestFalse(TEXT("Damaged file"), FReprologBookmark::Load(File, Loaded));
	TestFalse(TEXT("Missing file"), FReprologBookmark::Load(Directory / TEXT("none.json"), Loaded));
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologBookmarkTest, "Reprolog.Bookmark", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologBookmarkTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FBookmarkTestState> State = MakeShared<FBookmarkTestState>();
	GetMutableDefault<UReprologSettings>()->WatchedPlayerValues = { TEXT("BaseEyeHeight") };
	// A map with light, so that the screenshot has something to show.
	FAutomationEditorCommonUtils::LoadMap(TEXT("/Engine/Maps/Templates/Template_Default"));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		UWorld* World = GEditor->PlayWorld;
		APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		const TSharedPtr<SViewport> Viewport = World && World->GetGameViewport() ? World->GetGameViewport()->GetGameViewportWidget() : nullptr;
		if (!TestTrue(TEXT("Game is running"), Player && Player->GetPawn() && Viewport))
		{
			return true;
		}
		UReprologNodeLibrary::SetContext(TEXT("Quest"), TEXT("3"));
		Player->GetPawn()->SetActorLocation(FVector(500.0, -250.0, 400.0));
		Player->SetControlRotation(FRotator(-30.0, 150.0, 0.0));
		const FKey Key = GetDefault<UReprologSettings>()->BookmarkKey;

		// None of these save a bookmark.
		FSlateApplication::Get().ClearAllUserFocus();
		PressKey(Key);
		FSlateApplication::Get().SetAllUserFocus(Viewport);
		PressKey(Key, FModifierKeysState(false, false, true, false, false, false, false, false, false));
		PressKey(Key, FModifierKeysState(), true);
		PressKey(EKeys::F7);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		TestEqual(TEXT("Other keys save nothing"), FindBookmarks().Num(), State->Before.Num());
		PressKey(GetDefault<UReprologSettings>()->BookmarkKey);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		const TArray<FString> Added = FindBookmarks().Difference(State->Before).Array();
		FReprologBookmark Bookmark;
		if (!TestEqual(TEXT("One bookmark"), Added.Num(), 1) || !TestTrue(TEXT("Load"), FReprologBookmark::Load(FReprologBookmark::GetDirectory() / Added[0], Bookmark)))
		{
			return true;
		}
		const FString Directory = FReprologBookmark::GetDirectory();
		FString Text;
		FFileHelper::LoadFileToString(Text, *(Directory / Added[0]));
		AddInfo(Text);
		TestTrue(TEXT("Map"), Bookmark.Map.StartsWith(TEXT("/Engine/Maps/Templates/Template_Default")));
		TestTrue(TEXT("Pawn"), Bookmark.PawnLocation.Equals(FVector(500.0, -250.0, 400.0), 1.0));
		TestTrue(TEXT("Game time"), Bookmark.GameTime > 0.5);
		TestTrue(TEXT("Value"), Bookmark.Values.Num() == 1 && Bookmark.Values[0].Name == TEXT("BaseEyeHeight"));
		TestEqual(TEXT("Context"), Bookmark.Contexts.FindRef(TEXT("Quest")), FString(TEXT("3")));
		const bool bCanRender = FApp::CanEverRender() && !GUsingNullRHI;
		TestEqual(TEXT("Has a screenshot"), !Bookmark.Screenshot.IsEmpty(), bCanRender);
		if (bCanRender)
		{
			FImage Image;
			TestTrue(TEXT("Screenshot opens"), FImageUtils::LoadImage(*(Directory / Bookmark.Screenshot), Image));
			int64 Lit = 0;
			for (int32 Y = 0; Y < Image.SizeY; Y += 8)
			{
				for (int32 X = 0; X < Image.SizeX; X += 8)
				{
					Lit += Image.GetOnePixelLinear(X, Y).GetLuminance() > 0.01f ? 1 : 0;
				}
			}
			AddInfo(FString::Printf(TEXT("Screenshot %d x %d, %lld lit samples"), Image.SizeX, Image.SizeY, Lit));
			TestTrue(TEXT("Screenshot is not black"), Lit * 64 * 4 > static_cast<int64>(Image.SizeX) * Image.SizeY);
			IFileManager::Get().Copy(*(FPaths::ProjectIntermediateDir() / TEXT("ReprologBookmarkTest.png")), *(Directory / Bookmark.Screenshot));
			IFileManager::Get().Delete(*(Directory / Bookmark.Screenshot));
		}
		IFileManager::Get().Delete(*(Directory / Added[0]));
		return true;
	}));
	return true;
}

#endif
