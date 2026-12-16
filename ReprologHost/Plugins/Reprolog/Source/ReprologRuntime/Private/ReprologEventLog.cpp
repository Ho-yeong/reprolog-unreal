// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologEventLog.h"

#include "Async/Async.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Components/Widget.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "ReprologLog.h"
#include "ReprologProfile.h"
#include "ReprologSettings.h"
#include "ReprologWorldFields.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
	constexpr float SaveScanSeconds = 1.0f;

	// The engine gives file times in whole seconds. With those, a save in the same second as the start of play looks older than it.
	FDateTime GetPreciseFileTime(const TCHAR* Path, const FDateTime& EngineTime)
	{
#if PLATFORM_WINDOWS
		WIN32_FILE_ATTRIBUTE_DATA Data;
		if (::GetFileAttributesExW(*FPaths::ConvertRelativePathToFull(Path), GetFileExInfoStandard, &Data))
		{
			// Both count in 100 ns. Windows starts at the year 1601.
			const int64 Ticks = static_cast<int64>(Data.ftLastWriteTime.dwHighDateTime) << 32 | Data.ftLastWriteTime.dwLowDateTime;
			return FDateTime(1601, 1, 1) + FTimespan(Ticks);
		}
#endif
		return EngineTime;
	}

	const UReprologSettings& Settings()
	{
		return *GetDefault<UReprologSettings>();
	}

	// Tells server and client lines apart. Empty in a standalone game.
	FString WorldSuffix(const UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Standalone)
		{
			return FString();
		}
		if (World->GetNetMode() != NM_Client)
		{
			return TEXT(" [server]");
		}
		// The engine's own text for this depends on the editor language.
		return World->WorldType == EWorldType::PIE ? FString::Printf(TEXT(" [client %d]"), World->GetOutermost()->GetPIEInstanceID()) : FString(TEXT(" [client]"));
	}
}

void UReprologEventLog::Start()
{
	FWorldDelegates::OnWorldInitializedActors.AddUObject(this, &UReprologEventLog::OnWorldStarted);
	FWorldDelegates::OnWorldCleanup.AddUObject(this, &UReprologEventLog::OnWorldCleanup);
	FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddUObject(this, &UReprologEventLog::OnPreGarbageCollect);
	FCoreUObjectDelegates::GetPostGarbageCollect().AddUObject(this, &UReprologEventLog::OnPostGarbageCollect);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UReprologEventLog::Tick), SaveScanSeconds);
}

void UReprologEventLog::Stop()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	FWorldDelegates::OnWorldInitializedActors.RemoveAll(this);
	FWorldDelegates::OnWorldCleanup.RemoveAll(this);
	FCoreUObjectDelegates::GetPreGarbageCollectDelegate().RemoveAll(this);
	FCoreUObjectDelegates::GetPostGarbageCollect().RemoveAll(this);
	if (UGameViewportSubsystem* Viewport = GEngine ? GEngine->GetEngineSubsystem<UGameViewportSubsystem>() : nullptr)
	{
		Viewport->OnWidgetAdded.Remove(WidgetAddedHandle);
		Viewport->OnWidgetRemoved.Remove(WidgetRemovedHandle);
	}
}

void UReprologEventLog::OnWorldStarted(const FActorsInitializedParams& Params)
{
	UWorld* World = Params.World;
	if (!ReprologWorld::IsRecorded(World) || Worlds.Contains(World))
	{
		return;
	}
	if (Worlds.IsEmpty())
	{
		PlayStarted = FDateTime::UtcNow();
		KnownSaves.Reset();
	}
	Worlds.Add(World);
	if (Settings().bLogMapChange)
	{
		UE_LOG(LogReprolog, Log, TEXT("Map started: %s%s"), *ReprologWorld::GetPackageName(*World), *WorldSuffix(World));
	}

	World->AddOnActorDestroyedHandler(FOnActorDestroyed::FDelegate::CreateUObject(this, &UReprologEventLog::OnActorDestroyed));
	if (UGameInstance* GameInstance = World->GetGameInstance())
	{
		GameInstance->GetOnPawnControllerChanged().AddUniqueDynamic(this, &UReprologEventLog::OnPawnControllerChanged);
	}
	// The subsystem does not exist yet when the module starts.
	UGameViewportSubsystem* Viewport = GEngine ? GEngine->GetEngineSubsystem<UGameViewportSubsystem>() : nullptr;
	if (Viewport && !WidgetAddedHandle.IsValid())
	{
		WidgetAddedHandle = Viewport->OnWidgetAdded.AddUObject(this, &UReprologEventLog::OnWidgetAdded);
		WidgetRemovedHandle = Viewport->OnWidgetRemoved.AddUObject(this, &UReprologEventLog::OnWidgetRemoved);
	}
}

void UReprologEventLog::OnWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (Worlds.Remove(World) == 0)
	{
		return;
	}
	if (Settings().bLogMapChange)
	{
		UE_LOG(LogReprolog, Log, TEXT("Map ended: %s%s"), *ReprologWorld::GetPackageName(*World), *WorldSuffix(World));
	}
	for (auto It = PlayerPawns.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || It.Key()->GetWorld() == World)
		{
			It.RemoveCurrent();
		}
	}
	if (Worlds.IsEmpty())
	{
		// A save made just before the end would be missed by the next scan.
		if (Settings().bLogSaves)
		{
			LogNewSaves(FindSaveFiles(FPaths::ProjectSavedDir() / TEXT("SaveGames")), true);
		}
		ShownWidgets.Reset();
	}
}

void UReprologEventLog::OnPawnControllerChanged(APawn* Pawn, AController* Controller)
{
	if (!Pawn || !ReprologWorld::IsRecorded(Pawn->GetWorld()))
	{
		return;
	}
	TWeakObjectPtr<AController>* Known = PlayerPawns.Find(Pawn);
	if (Controller && Controller->IsPlayerController())
	{
		// Clients can report the same controller more than once.
		if (Known && *Known == Controller)
		{
			return;
		}
		PlayerPawns.Add(Pawn, Controller);
		Pawn->OnTakeAnyDamage.AddUniqueDynamic(this, &UReprologEventLog::OnPawnDamaged);
		if (Settings().bLogPossession)
		{
			UE_LOG(LogReprolog, Log, TEXT("Possessed: %s by %s%s"), *Pawn->GetName(), *Controller->GetName(), *WorldSuffix(Pawn->GetWorld()));
		}
		return;
	}
	if (!Known)
	{
		return;
	}
	const bool bPlayerLeft = !Known->IsExplicitlyNull();
	if (Controller)
	{
		// An AI took over, so this is no longer a player's pawn.
		PlayerPawns.Remove(Pawn);
		Pawn->OnTakeAnyDamage.RemoveDynamic(this, &UReprologEventLog::OnPawnDamaged);
	}
	else
	{
		// Kept: games often take the controller away at death and destroy the pawn later.
		Known->Reset();
	}
	if (bPlayerLeft && Settings().bLogPossession)
	{
		UE_LOG(LogReprolog, Log, TEXT("Unpossessed: %s%s"), *Pawn->GetName(), *WorldSuffix(Pawn->GetWorld()));
	}
}

void UReprologEventLog::OnPawnDamaged(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
{
	if (Settings().bLogDamage && DamagedActor)
	{
		UE_LOG(LogReprolog, Log, TEXT("Damage: %.1f to %s, causer %s, instigator %s, type %s%s"), Damage, *DamagedActor->GetName(), *GetNameSafe(DamageCauser), *GetNameSafe(InstigatedBy),
			DamageType ? *DamageType->GetClass()->GetName() : TEXT("None"), *WorldSuffix(DamagedActor->GetWorld()));
	}
}

void UReprologEventLog::OnActorDestroyed(AActor* Actor)
{
	CSV_SCOPED_TIMING_STAT(Reprolog, EventLog);
	APawn* Pawn = Cast<APawn>(Actor);
	if (Pawn && PlayerPawns.Remove(Pawn) > 0 && Settings().bLogPawnDestroyed)
	{
		const FVector Location = Pawn->GetActorLocation();
		UE_LOG(LogReprolog, Log, TEXT("Player pawn destroyed: %s at X=%.2f Y=%.2f Z=%.2f%s"), *Pawn->GetName(), Location.X, Location.Y, Location.Z, *WorldSuffix(Pawn->GetWorld()));
	}
}

void UReprologEventLog::OnWidgetAdded(UWidget* Widget, ULocalPlayer* Player)
{
	if (Widget && Settings().bLogWidgets && ReprologWorld::IsRecorded(Widget->GetWorld()))
	{
		ShownWidgets.Add(Widget);
		UE_LOG(LogReprolog, Log, TEXT("Widget added: %s"), *Widget->GetName());
	}
}

void UReprologEventLog::OnWidgetRemoved(UWidget* Widget)
{
	if (ShownWidgets.Remove(Widget) > 0 && Settings().bLogWidgets)
	{
		UE_LOG(LogReprolog, Log, TEXT("Widget removed: %s"), *Widget->GetName());
	}
}

void UReprologEventLog::OnPreGarbageCollect()
{
	CSV_SCOPED_TIMING_STAT(Reprolog, EventLog);
	GarbageCollectCycles = FPlatformTime::Cycles64();
	GarbageCollectFrame = GFrameCounter;
}

void UReprologEventLog::OnPostGarbageCollect()
{
	CSV_SCOPED_TIMING_STAT(Reprolog, EventLog);
	if (GarbageCollectCycles != 0 && !Worlds.IsEmpty() && Settings().bLogGarbageCollection)
	{
		const double Ms = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - GarbageCollectCycles);
		if (GFrameCounter == GarbageCollectFrame)
		{
			UE_LOG(LogReprolog, Log, TEXT("Garbage collection: %.2f ms"), Ms);
		}
		else
		{
			// Incremental collection: the time includes the frames in between.
			UE_LOG(LogReprolog, Log, TEXT("Garbage collection: spread over %llu frames, %.2f ms from start to end"), GFrameCounter - GarbageCollectFrame + 1, Ms);
		}
	}
	GarbageCollectCycles = 0;
}

bool UReprologEventLog::Tick(float DeltaSeconds)
{
	CSV_SCOPED_TIMING_STAT(Reprolog, EventLog);
	// The engine has no event for save games, so the default save folder is checked on a worker thread.
	if (SaveScan.IsValid())
	{
		if (!SaveScan.IsReady())
		{
			return true;
		}
		const TArray<FSaveFile> Files = SaveScan.Get();
		SaveScan.Reset();
		if (!Worlds.IsEmpty() && Settings().bLogSaves)
		{
			LogNewSaves(Files, false);
		}
	}
	if (!Worlds.IsEmpty() && Settings().bLogSaves)
	{
		SaveScan = Async(EAsyncExecution::ThreadPool, [Directory = FPaths::ProjectSavedDir() / TEXT("SaveGames")] { return FindSaveFiles(Directory); });
	}
	return true;
}

TArray<UReprologEventLog::FSaveFile> UReprologEventLog::FindSaveFiles(const FString& Directory)
{
	TArray<FSaveFile> Files;
	IFileManager::Get().IterateDirectoryStatRecursively(*Directory, [&Files, &Directory](const TCHAR* Path, const FFileStatData& Stat)
	{
		if (!Stat.bIsDirectory && FPaths::GetExtension(Path) == TEXT("sav"))
		{
			// A slot name can contain folders.
			FString Slot = FPaths::ChangeExtension(Path, TEXT(""));
			Slot.RemoveFromStart(Directory / TEXT(""));
			Files.Add({ MoveTemp(Slot), GetPreciseFileTime(Path, Stat.ModificationTime), Stat.FileSize });
		}
		return true;
	});
	return Files;
}

void UReprologEventLog::LogNewSaves(const TArray<FSaveFile>& Files, bool bFinal)
{
	const FDateTime Now = FDateTime::UtcNow();
	for (const FSaveFile& File : Files)
	{
		const FDateTime* Known = KnownSaves.Find(File.Slot);
		// A file that changed a moment ago may still be open. The next scan reports it.
		const bool bSettled = bFinal || (Now - File.Modified).GetTotalSeconds() > 0.2;
		if (File.Modified >= PlayStarted && bSettled && (!Known || *Known < File.Modified))
		{
			KnownSaves.Add(File.Slot, File.Modified);
			UE_LOG(LogReprolog, Log, TEXT("Save game written: %s (%lld bytes)"), *File.Slot, File.Size);
		}
	}
}
