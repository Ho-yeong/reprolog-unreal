// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologPlayFrom.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Framework/Notifications/NotificationManager.h"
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
#include "ReprologEditorSettings.h"
#include "ReprologLog.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "ReprologPlayFrom"

namespace
{
	// Some games show a menu or a loading screen before they give the player a pawn.
	constexpr double WaitForPawnSeconds = 60.0;

	// The game can change a value soon after it starts, for example when it loads a save.
	constexpr float CheckAfterSeconds = 2.0f;

	FTSTicker::FDelegateHandle GPlaceHandle;

	void Notify(const FText& Text, const FText& Details)
	{
		FNotificationInfo Info(Text);
		Info.SubText = Details;
		Info.ExpireDuration = 8.0f;
		Info.bFireAndForget = true;
		FSlateNotificationManager::Get().AddNotification(Info);
	}

	FText JoinNames(const TArray<FString>& Names)
	{
		return FText::FromString(FString::Join(Names, TEXT(", ")));
	}

	// The player pawn of the game with authority: a single player game or the server. Clients cannot change most values.
	APawn* FindAuthorityPawn(bool& bOnlyClients)
	{
		bOnlyClients = true;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.WorldType == EWorldType::PIE ? Context.World() : nullptr;
			if (!World || World->GetNetMode() == NM_Client)
			{
				continue;
			}
			bOnlyClients = false;
			const APlayerController* Player = World->HasBegunPlay() ? World->GetFirstPlayerController() : nullptr;
			if (APawn* Pawn = Player ? Player->GetPawn() : nullptr)
			{
				return Pawn;
			}
		}
		return nullptr;
	}

	void RestoreValues(APawn& Pawn, const ReprologRestore::FState& State)
	{
		const ReprologRestore::FResult Result = ReprologRestore::Restore(Pawn, State);
		TArray<FString> Names;
		for (const FReprologBookmarkValue& Value : Result.Restored)
		{
			Names.Add(Value.Name);
		}
		FText Details = Names.IsEmpty() ? LOCTEXT("NoneRestored", "No value was found in this game.") : JoinNames(Names);
		if (!Result.Missing.IsEmpty())
		{
			Details = FText::Format(LOCTEXT("Missing", "{0}\nNot found: {1}"), Details, JoinNames(Result.Missing));
		}
		if (!Result.Called.IsEmpty())
		{
			Details = FText::Format(LOCTEXT("Called", "{0}\nCalled ReprologRestore on {1}"), Details, JoinNames(Result.Called));
		}
		Notify(FText::Format(LOCTEXT("Restored", "Play from Here put back {0} of {1} values"), Result.Restored.Num(), State.Values.Num()), Details);

		if (Result.Restored.IsEmpty())
		{
			return;
		}
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakPawn = TWeakObjectPtr<APawn>(&Pawn), Restored = Result.Restored](float)
		{
			if (APawn* Pawn = WeakPawn.Get())
			{
				const TArray<FString> Changed = ReprologRestore::FindChanged(*Pawn, Restored);
				for (const FString& Line : Changed)
				{
					UE_LOG(LogReprolog, Log, TEXT("Changed by the game after Play from Here: %s"), *Line);
				}
				if (!Changed.IsEmpty())
				{
					Notify(LOCTEXT("Changed", "The game changed values after Play from Here"), FText::Format(LOCTEXT("ChangedDetails", "{0}\nThe game may set them when it starts or loads. ReprologRestore can put them back later."), JoinNames(Changed)));
				}
			}
			return false;
		}), CheckAfterSeconds);
	}

	void PlacePlayer(APlayerController& Player, APawn& Pawn, const ReprologPlayFrom::FPlace& Place)
	{
		const bool bIsTest = false;
		const bool bNoCheck = true;
		Pawn.TeleportTo(Place.Location, Place.Pawn.Get(FRotator(0.0, Place.View.Yaw, 0.0)), bIsTest, bNoCheck);
		Player.SetControlRotation(Place.View);
	}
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
	if (GetDefault<UReprologEditorSettings>()->bRestoreValues)
	{
		Place.Restore = ReprologRestore::FState{ Bookmark.Id, Bookmark.Values, Bookmark.Contexts };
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
	GPlaceHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Place, Started = FPlatformTime::Seconds(), bPlaced = false](float) mutable
	{
		if (!GEditor || !GEditor->IsPlaySessionInProgress() || FPlatformTime::Seconds() - Started > WaitForPawnSeconds)
		{
			return false;
		}
		if (!bPlaced)
		{
			const UWorld* World = GEditor->PlayWorld;
			APlayerController* Player = World && World->HasBegunPlay() ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
			APawn* Pawn = Player ? Player->GetPawn() : nullptr;
			if (!Pawn)
			{
				return true;
			}
			PlacePlayer(*Player, *Pawn, Place);
			bPlaced = true;
		}
		if (!Place.Restore || Place.Restore->Values.IsEmpty() && Place.Restore->Contexts.IsEmpty())
		{
			return false;
		}
		bool bOnlyClients = false;
		APawn* Pawn = FindAuthorityPawn(bOnlyClients);
		if (bOnlyClients)
		{
			Notify(LOCTEXT("ClientOnly", "Play from Here did not put the values back"), LOCTEXT("ClientOnlyDetails", "This game runs as a client of a server in another process. Values can only be put back on the server."));
			return false;
		}
		if (!Pawn)
		{
			return true;
		}
		RestoreValues(*Pawn, *Place.Restore);
		return false;
	}));
	return true;
}

bool ReprologPlayFrom::Start(const FReprologBookmark& Bookmark)
{
	return ReprologBookmarkActions::GoTo(Bookmark) && Start(GetPlace(Bookmark));
}

#undef LOCTEXT_NAMESPACE
