// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "Editor.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "LevelEditorViewport.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ReprologBookmark.h"
#include "ReprologBookmarkActions.h"
#include "RHI.h"
#include "SReprologBookmarks.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/SWindow.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologBookmarkWindowTest, "Reprolog.BookmarkWindow", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologBookmarkWindowTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("ReprologBookmarkWindowTest"));
	IFileManager::Get().DeleteDirectory(*Directory, false, true);

	FReprologBookmark First;
	First.Id = TEXT("20260101-000000-000");
	First.CreatedUtc = FDateTime(2026, 1, 1);
	First.Map = TEXT("/Engine/Maps/Templates/Template_Default");
	First.CameraLocation = FVector(123.0, 456.0, 789.0);
	First.CameraRotation = FRotator(-20.0, 70.0, 0.0);
	First.Screenshot = TEXT("../../outside.png");
	First.Values.Add({ TEXT("Health"), TEXT("75.00"), TEXT("Player") });
	TestTrue(TEXT("Save first"), First.Save(Directory));
	FReprologBookmark Second = First;
	Second.Id = TEXT("20260102-000000-000");
	Second.CreatedUtc = FDateTime(2026, 1, 2);
	Second.Map = TEXT("/Game/NoSuchMap");
	TestTrue(TEXT("Save second"), Second.Save(Directory));

	TArray<TSharedRef<FReprologBookmark>> All = ReprologBookmarkActions::LoadAll(Directory);
	if (!TestEqual(TEXT("Both load"), All.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("Newest first"), All[0]->Id, Second.Id);
	TestEqual(TEXT("Screenshot stays in the directory"), ReprologBookmarkActions::GetScreenshotFile(Directory, First), Directory / TEXT("outside.png"));

	TestTrue(TEXT("Note"), ReprologBookmarkActions::SetNote(Directory, First.Id, TEXT("Door does not open")));
	FReprologBookmark Loaded;
	FReprologBookmark::Load(Directory / First.Id + TEXT(".json"), Loaded);
	TestEqual(TEXT("Note is saved"), Loaded.Note, FString(TEXT("Door does not open")));
	TestEqual(TEXT("The rest is kept"), Loaded.Values.Num(), 1);
	TestFalse(TEXT("Note for a missing bookmark"), ReprologBookmarkActions::SetNote(Directory, TEXT("none"), TEXT("x")));

	TestTrue(TEXT("Search: words from the map and the note, any case"), ReprologBookmarkActions::Matches(Loaded, TEXT(" door TEMPLATE_")));
	TestTrue(TEXT("Search: nothing"), ReprologBookmarkActions::Matches(Loaded, TEXT(" ")));
	TestFalse(TEXT("Search: one word is missing"), ReprologBookmarkActions::Matches(Loaded, TEXT("door window")));
	const FDateTime Now(2026, 1, 1, 12);
	TestEqual(TEXT("Age: seconds"), ReprologBookmarkActions::GetAge(Now - FTimespan::FromSeconds(59.0), Now).ToString(), FString(TEXT("Just now")));
	TestEqual(TEXT("Age: minutes"), ReprologBookmarkActions::GetAge(Now - FTimespan::FromMinutes(59.9), Now).ToString(), FString(TEXT("59 min ago")));
	TestEqual(TEXT("Age: hours"), ReprologBookmarkActions::GetAge(Now - FTimespan::FromHours(23.9), Now).ToString(), FString(TEXT("23 h ago")));
	TestFalse(TEXT("Age: the clock of another computer"), ReprologBookmarkActions::GetAge(Now + FTimespan::FromHours(1.0), Now).ToString().Contains(TEXT("ago")));

	// Opens another map and moves the camera.
	FAutomationEditorCommonUtils::CreateNewMap();
	TestFalse(TEXT("Missing map has a reason"), ReprologBookmarkActions::GetProblem(Second).IsEmpty());
	TestFalse(TEXT("Missing map is not opened"), ReprologBookmarkActions::GoTo(Second));
	TestTrue(TEXT("Go"), ReprologBookmarkActions::GoTo(First));
	TestEqual(TEXT("Map is open"), GEditor->GetEditorWorldContext().World()->GetOutermost()->GetName(), First.Map);
	const FLevelEditorViewportClient* const* Viewport = GEditor->GetLevelViewportClients().FindByPredicate([&First](const FLevelEditorViewportClient* Client)
	{
		return Client->GetViewLocation().Equals(First.CameraLocation, 0.1) && Client->GetViewRotation().Equals(First.CameraRotation, 0.1);
	});
	TestNotNull(TEXT("Camera"), Viewport);

	// The window itself, with the files above.
	const TSharedRef<SReprologBookmarks> Window = SNew(SReprologBookmarks).Directory(Directory);
	Window->SlatePrepass(1.0f);
	Window->SetSearch(TEXT("door"));
	TestEqual(TEXT("Search shows one"), Window->GetNumShown(), 1);
	Window->SetSearch(TEXT("nothing like this"));
	TestEqual(TEXT("Search shows none"), Window->GetNumShown(), 0);
	Window->SetSearch(FString());
	TestEqual(TEXT("Both are shown"), Window->GetNumShown(), 2);
	if (!GUsingNullRHI)
	{
		// The screenshot is written after the bookmark. The window must not need to be opened again.
		TestFalse(TEXT("No screenshot yet"), Window->HasScreenshot());
		TArray<FColor> Pixels;
		Pixels.Init(FColor::Red, 16);
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(4, 4, Pixels, Png);
		FFileHelper::SaveArrayToFile(Png, *ReprologBookmarkActions::GetScreenshotFile(Directory, Second));
		Window->Update();
		TestTrue(TEXT("Screenshot that came later"), Window->HasScreenshot());
	}
	TestTrue(TEXT("Delete"), ReprologBookmarkActions::Delete(Directory, First));
	Window->Refresh();
	TestEqual(TEXT("One is left"), ReprologBookmarkActions::LoadAll(Directory).Num(), 1);

	// The menu entry and the tab.
	UToolMenu* Menu = UToolMenus::Get()->FindMenu(TEXT("LevelEditor.MainMenu.Tools"));
	FToolMenuSection* Section = Menu ? Menu->FindSection(TEXT("Reprolog")) : nullptr;
	TestTrue(TEXT("Menu entry"), Section && Section->FindEntry(TEXT("ReprologBookmarks")));
	// The engine cannot open windows without a renderer.
	if (!GUsingNullRHI)
	{
		const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->TryInvokeTab(FTabId(TEXT("ReprologBookmarks")));
		if (TestTrue(TEXT("Tab opens"), Tab.IsValid()))
		{
			Tab->RequestCloseTab();
		}
	}
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologFirstBookmarkTest, "Reprolog.BookmarkWindowFirst", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// The window is open and empty when the first bookmark is saved.
bool FReprologFirstBookmarkTest::RunTest(const FString& Parameters)
{
	if (GUsingNullRHI)
	{
		AddInfo(TEXT("Not run: needs a renderer"));
		return true;
	}
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("ReprologFirstBookmarkTest"));
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	const TSharedRef<SReprologBookmarks> Bookmarks = SNew(SReprologBookmarks).Directory(Directory);
	const TSharedRef<SWindow> Window = SNew(SWindow).ClientSize(FVector2D(900.0, 600.0)).FocusWhenFirstShown(false)[Bookmarks];
	FSlateApplication::Get().AddWindow(Window);
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Directory, Bookmarks]
	{
		TestEqual(TEXT("Empty at first"), Bookmarks->GetNumShown(), 0);
		FReprologBookmark Bookmark;
		Bookmark.Id = TEXT("20260101-000000-000");
		Bookmark.Map = TEXT("/Engine/Maps/Templates/Template_Default");
		Bookmark.Screenshot = Bookmark.Id + TEXT(".png");
		Bookmark.Save(Directory);
		Bookmarks->Update();
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Directory, Bookmarks]
	{
		TArray<FColor> Pixels;
		Pixels.Init(FColor::Red, 320 * 180);
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(320, 180, Pixels, Png);
		FFileHelper::SaveArrayToFile(Png, *(Directory / TEXT("20260101-000000-000.png")));
		Bookmarks->Update();
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Directory, Bookmarks, Window]
	{
		const FVector2D Size = Bookmarks->GetShownScreenshotSize();
		TestTrue(FString::Printf(TEXT("Screenshot is on screen, %s"), *Size.ToString()), Size.X > 100.0 && Size.Y > 50.0);
		TestEqual(TEXT("Shape is kept"), Size.X / FMath::Max(Size.Y, 1.0), 320.0 / 180.0, 0.05);
		Window->RequestDestroyWindow();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return true;
	}));
	return true;
}

#endif
