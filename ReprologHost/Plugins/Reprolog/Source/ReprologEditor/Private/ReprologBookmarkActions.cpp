// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologBookmarkActions.h"

#include "Algo/AllOf.h"
#include "Editor.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "LevelEditorViewport.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "WorldPartition/LoaderAdapter/LoaderAdapterShape.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionEditorLoaderAdapter.h"

#define LOCTEXT_NAMESPACE "ReprologBookmarks"

namespace
{
	FLevelEditorViewportClient* FindPerspectiveViewport()
	{
		if (GCurrentLevelEditingViewportClient && GCurrentLevelEditingViewportClient->IsPerspective())
		{
			return GCurrentLevelEditingViewportClient;
		}
		FLevelEditorViewportClient* const* Found = GEditor->GetLevelViewportClients().FindByPredicate([](const FLevelEditorViewportClient* Client) { return Client && Client->IsPerspective(); });
		return Found ? *Found : nullptr;
	}

	// In a partitioned map only some regions are loaded in the editor. Without this the place could look empty.
	void LoadRegion(UWorld& World, const FVector& Location)
	{
		static TWeakObjectPtr<UWorldPartition> LastPartition;
		static TArray<FBox> LoadedBoxes;
		UWorldPartition* Partition = World.GetWorldPartition();
		if (!Partition || !Partition->IsStreamingEnabledInEditor())
		{
			return;
		}
		if (LastPartition != Partition)
		{
			LastPartition = Partition;
			LoadedBoxes.Reset();
		}
		if (LoadedBoxes.ContainsByPredicate([&Location](const FBox& Box) { return Box.ExpandBy(Box.GetExtent() * -0.5).IsInsideXY(Location); }))
		{
			return;
		}
		// The same range as the engine's BugItGo command.
		const IConsoleVariable* RangeVariable = IConsoleManager::Get().FindConsoleVariable(TEXT("wp.Editor.LoadingRangeBugItGo"));
		const double Range = RangeVariable ? RangeVariable->GetInt() : 12800.0;
		const FVector Extent(Range, Range, HALF_WORLD_MAX);
		const FBox Box(Location - Extent, Location + Extent);
		LoadedBoxes.Add(Box);
		Partition->CreateEditorLoaderAdapter<FLoaderAdapterShape>(&World, Box, TEXT("Reprolog Bookmark"))->GetLoaderAdapter()->Load();
	}
}

TArray<TSharedRef<FReprologBookmark>> ReprologBookmarkActions::LoadAll(const FString& Directory)
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.json")), true, false);
	TArray<TSharedRef<FReprologBookmark>> Bookmarks;
	for (const FString& File : Files)
	{
		const TSharedRef<FReprologBookmark> Bookmark = MakeShared<FReprologBookmark>();
		if (FReprologBookmark::Load(Directory / File, *Bookmark))
		{
			Bookmarks.Add(Bookmark);
		}
	}
	Bookmarks.Sort([](const TSharedRef<FReprologBookmark>& A, const TSharedRef<FReprologBookmark>& B) { return A->CreatedUtc > B->CreatedUtc; });
	return Bookmarks;
}

bool ReprologBookmarkActions::Matches(const FReprologBookmark& Bookmark, const FString& Search)
{
	TArray<FString> Words;
	Search.ParseIntoArrayWS(Words);
	const FString Name = FPackageName::GetShortName(Bookmark.Map);
	return Algo::AllOf(Words, [&](const FString& Word) { return Name.Contains(Word) || Bookmark.Note.Contains(Word); });
}

FText ReprologBookmarkActions::GetAge(const FDateTime& CreatedUtc, const FDateTime& NowUtc)
{
	const FTimespan Age = NowUtc - CreatedUtc;
	// Bookmarks from another computer can be ahead of this one's clock.
	if (Age < FTimespan::Zero() || Age >= FTimespan::FromDays(1.0))
	{
		return FText::AsDateTime(CreatedUtc, EDateTimeStyle::Medium, EDateTimeStyle::Short);
	}
	if (Age < FTimespan::FromMinutes(1.0))
	{
		return LOCTEXT("JustNow", "Just now");
	}
	if (Age < FTimespan::FromHours(1.0))
	{
		return FText::Format(LOCTEXT("MinutesAgo", "{0} min ago"), FMath::FloorToInt32(Age.GetTotalMinutes()));
	}
	return FText::Format(LOCTEXT("HoursAgo", "{0} h ago"), FMath::FloorToInt32(Age.GetTotalHours()));
}

FText ReprologBookmarkActions::GetProblem(const FReprologBookmark& Bookmark)
{
	if (GEditor->PlayWorld || GEditor->IsPlaySessionInProgress())
	{
		return LOCTEXT("Playing", "Stop Play In Editor first.");
	}
	if (Bookmark.Map.StartsWith(TEXT("/Temp/")))
	{
		return LOCTEXT("UnsavedMap", "This bookmark was made in a map that was never saved.");
	}
	if (!FPackageName::IsValidLongPackageName(Bookmark.Map) || !FPackageName::DoesPackageExist(Bookmark.Map))
	{
		return FText::Format(LOCTEXT("NoMap", "This project has no map {0}."), FText::FromString(Bookmark.Map));
	}
	return FText::GetEmpty();
}

bool ReprologBookmarkActions::GoTo(const FReprologBookmark& Bookmark)
{
	if (!GetProblem(Bookmark).IsEmpty())
	{
		return false;
	}
	const UWorld* Current = GEditor->GetEditorWorldContext().World();
	if (!Current || Current->GetOutermost()->GetName() != Bookmark.Map)
	{
		const bool bPromptUser = true;
		const bool bSaveMaps = true;
		const bool bSaveContent = false;
		FString File;
		if (!FEditorFileUtils::SaveDirtyPackages(bPromptUser, bSaveMaps, bSaveContent)
			|| !FPackageName::TryConvertLongPackageNameToFilename(Bookmark.Map, File, FPackageName::GetMapPackageExtension())
			|| !FEditorFileUtils::LoadMap(File))
		{
			return false;
		}
	}
	UWorld* World = GEditor->GetEditorWorldContext().World();
	FLevelEditorViewportClient* Viewport = FindPerspectiveViewport();
	if (!World || !Viewport)
	{
		return false;
	}
	LoadRegion(*World, Bookmark.CameraLocation);
	// A viewport that pilots an actor would move that actor.
	Viewport->SetActorLock(nullptr);
	Viewport->SetViewLocation(Bookmark.CameraLocation);
	Viewport->SetViewRotation(Bookmark.CameraRotation);
	Viewport->Invalidate();
	return true;
}

bool ReprologBookmarkActions::SetNote(const FString& Directory, const FString& Id, const FString& Note)
{
	FReprologBookmark Bookmark;
	if (!FReprologBookmark::Load(Directory / Id + TEXT(".json"), Bookmark))
	{
		return false;
	}
	Bookmark.Note = Note;
	return Bookmark.Save(Directory);
}

bool ReprologBookmarkActions::Delete(const FString& Directory, const FReprologBookmark& Bookmark)
{
	if (!IFileManager::Get().Delete(*(Directory / Bookmark.Id + TEXT(".json"))))
	{
		return false;
	}
	const FString Image = GetScreenshotFile(Directory, Bookmark);
	if (!Image.IsEmpty())
	{
		IFileManager::Get().Delete(*Image, false, false, true);
	}
	return true;
}

FString ReprologBookmarkActions::GetScreenshotFile(const FString& Directory, const FReprologBookmark& Bookmark)
{
	// Bookmark files can come from other people. Only a PNG next to the bookmark is used.
	const FString Name = FPaths::GetCleanFilename(Bookmark.Screenshot);
	return FPaths::GetExtension(Name) == TEXT("png") ? Directory / Name : FString();
}

#undef LOCTEXT_NAMESPACE
