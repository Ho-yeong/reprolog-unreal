// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologWorldEvents.h"

#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "ReprologSession.h"
#include "ReprologWriter.h"
#include "UObject/Package.h"

namespace
{
	bool IsRecordedWorld(const UWorld* World)
	{
		return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
	}

	FString GetPackageNameWithoutPIE(const UObject& Object)
	{
		return UWorld::RemovePIEPrefix(Object.GetOutermost()->GetName());
	}

	const TCHAR* NetModeToString(ENetMode NetMode)
	{
		switch (NetMode)
		{
		case NM_DedicatedServer: return TEXT("dedicated_server");
		case NM_ListenServer: return TEXT("listen_server");
		case NM_Client: return TEXT("client");
		default: return TEXT("standalone");
		}
	}

	void WriteWorldFields(FReprologJsonWriter& Json, const TCHAR* Type, const UWorld& World)
	{
		Json.WriteValue(TEXT("type"), Type);
		Json.WriteValue(TEXT("map"), GetPackageNameWithoutPIE(World));
		if (World.WorldType == EWorldType::PIE)
		{
			Json.WriteValue(TEXT("pie_instance"), World.GetOutermost()->GetPIEInstanceID());
		}
	}
}

FReprologWorldEvents::FReprologWorldEvents(FReprologWriter& InWriter)
	: Writer(InWriter)
{
	FWorldDelegates::OnWorldInitializedActors.AddRaw(this, &FReprologWorldEvents::OnWorldStarted);
	FWorldDelegates::OnWorldCleanup.AddRaw(this, &FReprologWorldEvents::OnWorldCleanup);
	FWorldDelegates::LevelAddedToWorld.AddRaw(this, &FReprologWorldEvents::OnLevelAdded);
	FWorldDelegates::LevelRemovedFromWorld.AddRaw(this, &FReprologWorldEvents::OnLevelRemoved);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FReprologWorldEvents::Tick), 0.25f);
}

FReprologWorldEvents::~FReprologWorldEvents()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	FWorldDelegates::OnWorldInitializedActors.RemoveAll(this);
	FWorldDelegates::OnWorldCleanup.RemoveAll(this);
	FWorldDelegates::LevelAddedToWorld.RemoveAll(this);
	FWorldDelegates::LevelRemovedFromWorld.RemoveAll(this);
}

bool FReprologWorldEvents::Tick(float DeltaSeconds)
{
	const bool bListening = Writer.IsListening();
	if (bListening && !bWasListening)
	{
		// The app may start after the map was loaded.
		UpdateSession();
		for (const TWeakObjectPtr<UWorld>& World : Worlds)
		{
			if (World.IsValid())
			{
				WriteMap(TEXT("map_current"), *World);
			}
		}
	}
	bWasListening = bListening;
	return true;
}

void FReprologWorldEvents::OnWorldStarted(const FActorsInitializedParams& Params)
{
	if (IsRecordedWorld(Params.World) && !Worlds.Contains(Params.World))
	{
		Worlds.Add(Params.World);
		UpdateSession();
		WriteMap(TEXT("map_start"), *Params.World);
	}
}

void FReprologWorldEvents::OnWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (Worlds.Remove(World) > 0)
	{
		WriteMap(TEXT("map_end"), *World);
		UpdateSession();
	}
}

void FReprologWorldEvents::OnLevelAdded(ULevel* Level, UWorld* World)
{
	WriteLevel(TEXT("level_added"), Level, World);
}

void FReprologWorldEvents::OnLevelRemoved(ULevel* Level, UWorld* World)
{
	WriteLevel(TEXT("level_removed"), Level, World);
}

void FReprologWorldEvents::WriteMap(const TCHAR* Type, const UWorld& World)
{
	Writer.AddEvent(EReprologEventKind::Engine, [Type, &World](FReprologJsonWriter& Json)
	{
		WriteWorldFields(Json, Type, World);
		Json.WriteValue(TEXT("net_mode"), NetModeToString(World.GetNetMode()));
		Json.WriteValue(TEXT("streamed_levels"), FMath::Max(World.GetNumLevels() - 1, 0));
	});
	if (FCString::Strcmp(Type, TEXT("map_current")) == 0)
	{
		// One line for each level: a partitioned map can have more levels than fit in one event.
		for (const ULevel* Level : World.GetLevels())
		{
			if (Level && !Level->IsPersistentLevel())
			{
				WriteLevel(TEXT("level_current"), Level, &World);
			}
		}
	}
}

void FReprologWorldEvents::WriteLevel(const TCHAR* Type, const ULevel* Level, const UWorld* World)
{
	// The level is null when the engine reports a whole world at once. map_end covers that.
	if (Level && IsRecordedWorld(World))
	{
		Writer.AddEvent(EReprologEventKind::Engine, [Type, Level, World](FReprologJsonWriter& Json)
		{
			WriteWorldFields(Json, Type, *World);
			Json.WriteValue(TEXT("level"), GetPackageNameWithoutPIE(*Level));
		});
	}
}

void FReprologWorldEvents::UpdateSession()
{
	const bool bPlayInEditor = Worlds.ContainsByPredicate([](const TWeakObjectPtr<UWorld>& World)
	{
		return World.IsValid() && World->WorldType == EWorldType::PIE;
	});
	Writer.SetSession(BuildReprologSessionJson(bPlayInEditor));
}
