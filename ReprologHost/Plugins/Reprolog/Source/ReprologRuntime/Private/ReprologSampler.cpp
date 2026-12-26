// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologSampler.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "ReprologLog.h"
#include "ReprologProfile.h"
#include "ReprologSettings.h"
#include "ReprologWorldFields.h"
#include "ReprologWriter.h"

namespace
{
	constexpr double SampleIntervalMs = 100.0;

	// The first player of this machine. Null on a dedicated server.
	const APlayerController* FindLocalPlayer(const UWorld& World)
	{
		for (FConstPlayerControllerIterator It = World.GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Controller = It->Get();
			if (Controller && Controller->IsLocalController())
			{
				return Controller;
			}
		}
		return nullptr;
	}

	void WriteFrameFields(FReprologJsonWriter& Json, const UWorld& World)
	{
		Json.WriteValue(TEXT("frame"), static_cast<int64>(GFrameCounter));
		ReprologWorld::WriteNumber(Json, TEXT("game_time"), World.GetTimeSeconds(), 3);
		Json.WriteValue(TEXT("foreground"), FApp::HasFocus());
	}
}

FReprologSampler::FReprologSampler(FReprologWriter& InWriter)
	: Writer(InWriter)
{
	FCoreDelegates::OnEndFrame.AddRaw(this, &FReprologSampler::OnEndFrame);
}

FReprologSampler::~FReprologSampler()
{
	FCoreDelegates::OnEndFrame.RemoveAll(this);
}

void FReprologSampler::OnEndFrame()
{
	CSV_SCOPED_TIMING_STAT(Reprolog, Sampler);
	// Hitches are also logged while the app is not running.
	const UReprologSettings& Settings = *GetDefault<UReprologSettings>();
	const bool bListening = Writer.IsListening();
	if (!GEngine || (!bListening && !Settings.bLogHitches))
	{
		LastFrameCycles = 0;
		return;
	}

	TArray<const UWorld*, TInlineAllocator<4>> Worlds;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		const UWorld* World = Context.World();
		if (ReprologWorld::IsRecorded(World) && World->HasBegunPlay())
		{
			Worlds.Add(World);
		}
	}
	if (Worlds.IsEmpty())
	{
		LastFrameCycles = 0;
		return;
	}

	const uint64 Now = FPlatformTime::Cycles64();
	if (LastFrameCycles == 0)
	{
		// The frame that started the game is not measured.
		LastFrameCycles = Now;
		LastSampleCycles = Now;
		WorstFrameMs = 0.0;
		FramesSinceSample = 0;
		return;
	}

	const double FrameMs = FPlatformTime::ToMilliseconds64(Now - LastFrameCycles);
	LastFrameCycles = Now;
	if (FrameMs >= Settings.HitchThresholdMs)
	{
		if (Settings.bLogHitches)
		{
			UE_LOG(LogReprolog, Log, TEXT("Hitch: %.2f ms"), FrameMs);
		}
		WriteHitch(*Worlds[0], FrameMs);
	}

	if (!bListening)
	{
		LastSampleCycles = Now;
		WorstFrameMs = 0.0;
		FramesSinceSample = 0;
		return;
	}
	WorstFrameMs = FMath::Max(WorstFrameMs, FrameMs);
	++FramesSinceSample;

	const double ElapsedMs = FPlatformTime::ToMilliseconds64(Now - LastSampleCycles);
	if (ElapsedMs >= SampleIntervalMs)
	{
		for (const UWorld* World : Worlds)
		{
			WriteSample(*World, FramesSinceSample * 1000.0 / ElapsedMs);
		}
		// Carries the overshoot to the next interval, so that the rate stays at ten a second.
		const double OvershootMs = FMath::Min(ElapsedMs - SampleIntervalMs, SampleIntervalMs * 0.5);
		LastSampleCycles = Now - static_cast<uint64>(OvershootMs / 1000.0 / FPlatformTime::GetSecondsPerCycle64());
		WorstFrameMs = 0.0;
		FramesSinceSample = 0;
	}
}

void FReprologSampler::WriteSample(const UWorld& World, double FramesPerSecond) const
{
	Writer.AddEvent(EReprologEventKind::Sample, [this, &World, FramesPerSecond](FReprologJsonWriter& Json)
	{
		ReprologWorld::WriteFields(Json, World);
		WriteFrameFields(Json, World);
		Json.WriteValue(TEXT("paused"), World.IsPaused());
		// Slow motion or fast forward. Written only when the game runs at another speed.
		const AWorldSettings* WorldSettings = World.GetWorldSettings(false, false);
		const float Dilation = WorldSettings ? WorldSettings->GetEffectiveTimeDilation() : 1.0f;
		if (!FMath::IsNearlyEqual(Dilation, 1.0f))
		{
			ReprologWorld::WriteNumber(Json, TEXT("dilation"), Dilation, 3);
		}
		ReprologWorld::WriteNumber(Json, TEXT("fps"), FramesPerSecond, 1);
		ReprologWorld::WriteNumber(Json, TEXT("worst_ms"), WorstFrameMs, 2);

		const APlayerController* Player = FindLocalPlayer(World);
		if (!Player)
		{
			return;
		}
		if (const APawn* Pawn = Player->GetPawn())
		{
			const FVector Location = Pawn->GetActorLocation();
			const FRotator Rotation = Pawn->GetActorRotation();
			ReprologWorld::WriteVector(Json, TEXT("pawn_pos"), Location.X, Location.Y, Location.Z);
			ReprologWorld::WriteVector(Json, TEXT("pawn_rot"), Rotation.Pitch, Rotation.Yaw, Rotation.Roll);
		}
		if (const APlayerCameraManager* Camera = Player->PlayerCameraManager)
		{
			const FVector Location = Camera->GetCameraLocation();
			const FRotator Rotation = Camera->GetCameraRotation();
			ReprologWorld::WriteVector(Json, TEXT("cam_pos"), Location.X, Location.Y, Location.Z);
			ReprologWorld::WriteVector(Json, TEXT("cam_rot"), Rotation.Pitch, Rotation.Yaw, Rotation.Roll);
			ReprologWorld::WriteNumber(Json, TEXT("cam_fov"), Camera->GetFOVAngle(), 2);
		}
	});
}

void FReprologSampler::WriteHitch(const UWorld& World, double FrameMs) const
{
	Writer.AddEvent(EReprologEventKind::Engine, [&World, FrameMs](FReprologJsonWriter& Json)
	{
		Json.WriteValue(TEXT("type"), TEXT("hitch"));
		ReprologWorld::WriteFields(Json, World);
		WriteFrameFields(Json, World);
		ReprologWorld::WriteNumber(Json, TEXT("ms"), FrameMs, 2);
	});
}
