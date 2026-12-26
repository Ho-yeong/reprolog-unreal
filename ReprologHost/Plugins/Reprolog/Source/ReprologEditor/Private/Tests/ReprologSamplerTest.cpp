// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologSampler.h"

#include "Dom/JsonObject.h"
#include "Editor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ReprologWriter.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	struct FSamplerTestState
	{
		FString Directory;
		TUniquePtr<FReprologWriter> Writer;
		TUniquePtr<FReprologSampler> Sampler;
		uint64 StallFrame = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologSamplerTest, "Reprolog.Sampler", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologSamplerTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FSamplerTestState> State = MakeShared<FSamplerTestState>();
	State->Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("ReprologSamplerTest"));
	IFileManager::Get().DeleteDirectory(*State->Directory, false, true);
	IFileManager::Get().MakeDirectory(*State->Directory, true);
	FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"app_pid\":1,\"updated_qpc\":%llu}"), FPlatformTime::Cycles64()), *(State->Directory / TEXT("listening.json")));

	FReprologWriterConfig Config;
	Config.Directory = State->Directory;
	Config.ListeningTimeoutSeconds = 600.0;
	Config.SegmentSeconds = 600.0;
	State->Writer = MakeUnique<FReprologWriter>(Config, TEXT("{}"));
	State->Sampler = MakeUnique<FReprologSampler>(*State->Writer);

	FAutomationEditorCommonUtils::CreateNewMap();
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]
	{
		const APlayerController* Player = GEditor->PlayWorld ? GEditor->PlayWorld->GetFirstPlayerController() : nullptr;
		if (TestTrue(TEXT("Player has a pawn"), Player && Player->GetPawn()))
		{
			Player->GetPawn()->SetActorLocation(FVector(1234.5, -600.25, 5000.0));
		}
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(3.0f));
	// Samples so far ran at normal speed. The ones after the stall run at half speed.
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([State]
	{
		if (GEditor->PlayWorld)
		{
			GEditor->PlayWorld->GetWorldSettings()->SetTimeDilation(0.5f);
		}
		State->StallFrame = GFrameCounter;
		FPlatformProcess::Sleep(0.3f);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		State->Sampler.Reset();
		State->Writer.Reset();

		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *(State->Directory / FString::Printf(TEXT("seg-%u-0.jsonl"), FPlatformProcess::GetCurrentProcessId())));
		const double SecondsPerCycle = FPlatformTime::GetSecondsPerCycle64();
		int32 Samples = 0;
		TArray<int64> StallHitches;
		TArray<double> Intervals;
		double LastTime = 0.0;
		double LastGameTime = -1.0;
		TSharedPtr<FJsonObject> First;
		TSharedPtr<FJsonObject> Last;
		for (const FString& Line : Lines)
		{
			TSharedPtr<FJsonObject> Object;
			if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line), Object) || !Object.IsValid())
			{
				TestTrue(TEXT("Line parses: ") + Line, Line.IsEmpty());
				continue;
			}
			if (Object->GetStringField(TEXT("kind")) == TEXT("sample"))
			{
				const double Time = Object->GetNumberField(TEXT("q")) * SecondsPerCycle;
				if (Samples++ > 0)
				{
					Intervals.Add(Time - LastTime);
				}
				LastTime = Time;
				TestTrue(TEXT("Game time increases"), Object->GetNumberField(TEXT("game_time")) > LastGameTime);
				LastGameTime = Object->GetNumberField(TEXT("game_time"));
				if (!First.IsValid())
				{
					First = Object;
				}
				Last = Object;
			}
			else if (Object->GetStringField(TEXT("type")) == TEXT("hitch"))
			{
				AddInfo(Line);
				// Only the frame made slow above. The computer itself can stall at any other time.
				const int64 Frame = static_cast<int64>(Object->GetNumberField(TEXT("frame")));
				const int64 StallFrame = static_cast<int64>(State->StallFrame);
				if (Object->GetNumberField(TEXT("ms")) >= 300.0 && (Frame == StallFrame || Frame == StallFrame + 1))
				{
					StallHitches.Add(Frame);
				}
			}
		}
		TestTrue(TEXT("The 300 ms frame is a hitch"), StallHitches.Num() > 0);
		TestEqual(TEXT("A frame is one hitch at most"), TSet<int64>(StallHitches).Num(), StallHitches.Num());
		if (TestTrue(TEXT("Samples exist"), Last.IsValid() && Samples > 1))
		{
			AddInfo(Lines.Last(1));
			// The median, because starting PIE can stall the editor for longer than one interval.
			Intervals.Sort();
			const double Interval = Intervals[Intervals.Num() / 2];
			AddInfo(FString::Printf(TEXT("\"q\" %d samples, %.1f ms apart"), Samples, Interval * 1000.0));
			TestTrue(TEXT("About ten samples a second"), Interval > 0.08 && Interval < 0.12);
			const TArray<TSharedPtr<FJsonValue>>* Position = nullptr;
			if (TestTrue(TEXT("Pawn position"), Last->TryGetArrayField(TEXT("pawn_pos"), Position)))
			{
				TestEqual(TEXT("X"), (*Position)[0]->AsNumber(), 1234.5);
				TestEqual(TEXT("Y"), (*Position)[1]->AsNumber(), -600.25);
				TestEqual(TEXT("Z"), (*Position)[2]->AsNumber(), 5000.0);
			}
			TestFalse(TEXT("No dilation at normal speed"), First->HasField(TEXT("dilation")));
			TestEqual(TEXT("dilation"), Last->GetNumberField(TEXT("dilation")), 0.5);
			TestTrue(TEXT("Camera position"), Last->HasField(TEXT("cam_pos")));
		}
		IFileManager::Get().DeleteDirectory(*State->Directory, false, true);
		return true;
	}));
	return true;
}

#endif
