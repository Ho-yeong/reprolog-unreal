// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologPlayFrom.h"

#include "Containers/Ticker.h"
#include "Editor.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "IAssetViewport.h"
#include "LevelEditor.h"
#include "Modules/ModuleManager.h"
#include "PlayInEditorDataTypes.h"
#include "ReprologBookmark.h"
#include "ReprologBookmarkActions.h"

namespace
{
	// Some games show a menu or a loading screen before they give the player a pawn.
	constexpr double WaitForPawnSeconds = 60.0;

	FTSTicker::FDelegateHandle GPlaceHandle;

	bool ReadNumber(const TCHAR*& Cursor, double& OutValue)
	{
		while (FChar::IsWhitespace(*Cursor) || *Cursor == TEXT(','))
		{
			++Cursor;
		}
		const TCHAR* Start = Cursor;
		Cursor += *Cursor == TEXT('-') || *Cursor == TEXT('+') ? 1 : 0;
		bool bDigits = false;
		while (FChar::IsDigit(*Cursor) || *Cursor == TEXT('.'))
		{
			bDigits |= FChar::IsDigit(*Cursor);
			++Cursor;
		}
		if (!bDigits)
		{
			Cursor = Start;
			return false;
		}
		OutValue = FCString::Atod(*FString(static_cast<int32>(Cursor - Start), Start));
		return true;
	}

	void PlacePlayer(APlayerController& Player, APawn& Pawn, const ReprologPlayFrom::FPlace& Place)
	{
		const bool bIsTest = false;
		const bool bNoCheck = true;
		Pawn.TeleportTo(Place.Location, Place.Pawn.Get(FRotator(0.0, Place.View.Yaw, 0.0)), bIsTest, bNoCheck);
		Player.SetControlRotation(Place.View);
	}
}

bool ReprologPlayFrom::ParseBugItGo(const FString& Text, FPlace& OutPlace)
{
	const TCHAR* const Command = TEXT("BugItGo");
	// The last one, because a log line can repeat the command's name before it.
	const int32 Found = Text.Find(Command, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
	if (Found == INDEX_NONE)
	{
		return false;
	}
	const TCHAR* Cursor = *Text + Found + FCString::Strlen(Command);
	double Numbers[6] = {};
	int32 Count = 0;
	while (Count < UE_ARRAY_COUNT(Numbers) && ReadNumber(Cursor, Numbers[Count]))
	{
		++Count;
	}
	// A position, or a position with a full rotation.
	if (Count != 3 && Count != 6)
	{
		return false;
	}
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		if (FMath::Abs(Numbers[Axis]) > HALF_WORLD_MAX)
		{
			return false;
		}
	}
	OutPlace = FPlace();
	OutPlace.Location = FVector(Numbers[0], Numbers[1], Numbers[2]);
	OutPlace.View = FRotator(Numbers[3], Numbers[4], Numbers[5]).GetNormalized();
	return true;
}

ReprologPlayFrom::FPlace ReprologPlayFrom::GetPlace(const FReprologBookmark& Bookmark)
{
	FPlace Place;
	Place.View = Bookmark.CameraRotation;
	if (Bookmark.PawnClass.IsEmpty())
	{
		Place.Location = Bookmark.CameraLocation;
	}
	else
	{
		Place.Location = Bookmark.PawnLocation;
		Place.Pawn = Bookmark.PawnRotation;
	}
	return Place;
}

void ReprologPlayFrom::Cancel()
{
	FTSTicker::GetCoreTicker().RemoveTicker(GPlaceHandle);
	GPlaceHandle.Reset();
}

bool ReprologPlayFrom::Start(const FPlace& Place)
{
	if (GEditor->PlayWorld || GEditor->IsPlaySessionInProgress())
	{
		return false;
	}
	FRequestPlaySessionParams Params;
	Params.StartLocation = Place.Location;
	Params.StartRotation = FRotator(0.0, Place.View.Yaw, 0.0);
	if (FLevelEditorModule* LevelEditor = FModuleManager::GetModulePtr<FLevelEditorModule>(TEXT("LevelEditor")))
	{
		if (const TSharedPtr<IAssetViewport> Viewport = LevelEditor->GetFirstActiveViewport())
		{
			Params.DestinationSlateViewport = Viewport;
		}
	}
	GEditor->RequestPlaySession(Params);

	// The engine starts the player at the place, but drops the pitch, and games can choose their own start point.
	Cancel();
	GPlaceHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Place, Started = FPlatformTime::Seconds()](float)
	{
		if (!GEditor || !GEditor->IsPlaySessionInProgress() || FPlatformTime::Seconds() - Started > WaitForPawnSeconds)
		{
			return false;
		}
		const UWorld* World = GEditor->PlayWorld;
		APlayerController* Player = World && World->HasBegunPlay() ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
		APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (!Pawn)
		{
			return true;
		}
		PlacePlayer(*Player, *Pawn, Place);
		return false;
	}));
	return true;
}

bool ReprologPlayFrom::Start(const FReprologBookmark& Bookmark)
{
	return ReprologBookmarkActions::GoTo(Bookmark) && Start(GetPlace(Bookmark));
}
