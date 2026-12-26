// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologWorldEvents.h"

#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/LevelStreamingDynamic.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ReprologEditorSettings.h"
#include "ReprologSettings.h"
#include "ReprologWriter.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	struct FWorldEventsTestState
	{
		FString Directory;
		TUniquePtr<FReprologWriter> Writer;
		TUniquePtr<FReprologWorldEvents> Events;
		TWeakObjectPtr<ULevelStreamingDynamic> Streaming;

		void Listen() const
		{
			FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"app_pid\":1,\"updated_qpc\":%llu}"), FPlatformTime::Cycles64()), *(Directory / TEXT("listening.json")));
		}

		TSharedPtr<FJsonObject> ReadSession() const
		{
			FString Text;
			TSharedPtr<FJsonObject> Object;
			FFileHelper::LoadFileToString(Text, *(Directory / FString::Printf(TEXT("session-%u.json"), FPlatformProcess::GetCurrentProcessId())));
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Object);
			return Object;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologWorldEventsTest, "Reprolog.WorldEvents", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologWorldEventsTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FWorldEventsTestState> State = MakeShared<FWorldEventsTestState>();
	State->Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("ReprologWorldEventsTest"));
	IFileManager::Get().DeleteDirectory(*State->Directory, false, true);
	IFileManager::Get().MakeDirectory(*State->Directory, true);

	FReprologWriterConfig Config;
	Config.Directory = State->Directory;
	Config.ListeningTimeoutSeconds = 600.0;
	Config.ListeningPollSeconds = 0.05;
	Config.SegmentSeconds = 600.0;
	Config.FlushIntervalMs = 20;
	State->Writer = MakeUnique<FReprologWriter>(Config, TEXT("{}"));
	State->Events = MakeUnique<FReprologWorldEvents>(*State->Writer);

	FAutomationEditorCommonUtils::CreateNewMap();

	// First run: the app starts after the map and a streamed level were loaded.
	const auto StreamLevel = [this, State]
	{
		bool bSuccess = false;
		if (TestNotNull(TEXT("PIE world"), GEditor->PlayWorld.Get()))
		{
			State->Streaming = ULevelStreamingDynamic::LoadLevelInstance(GEditor->PlayWorld, TEXT("/Engine/Maps/Entry"), FVector::ZeroVector, FRotator::ZeroRotator, bSuccess);
		}
		TestTrue(TEXT("Level instance is created"), bSuccess);
		return true;
	};
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(StreamLevel));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([State] { State->Listen(); return true; }));
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([State] { return State->Writer->IsListening(); }, [this] { AddError(TEXT("The app was not found in time")); return true; }, 10.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		const TSharedPtr<FJsonObject> Session = State->ReadSession();
		if (TestTrue(TEXT("Session parses"), Session.IsValid()))
		{
			TestTrue(TEXT("pie during PIE"), Session->GetBoolField(TEXT("pie")));
			TestTrue(TEXT("cvars"), Session->GetObjectField(TEXT("cvars"))->HasField(TEXT("sg.ShadowQuality")));
			TestEqual(TEXT("engine_family"), Session->GetStringField(TEXT("engine_family")), FString(TEXT("unreal")));
			const TSharedPtr<FJsonObject>* Space = nullptr;
			if (TestTrue(TEXT("space"), Session->TryGetObjectField(TEXT("space"), Space)))
			{
				TestEqual(TEXT("space unit"), (*Space)->GetStringField(TEXT("unit")), FString(TEXT("cm")));
				TestEqual(TEXT("space up"), (*Space)->GetStringField(TEXT("up")), FString(TEXT("z")));
				TestEqual(TEXT("space handed"), (*Space)->GetStringField(TEXT("handed")), FString(TEXT("left")));
			}
			TestTrue(TEXT("editor"), Session->GetBoolField(TEXT("editor")));
			const TSharedPtr<FJsonObject>* SessionSettings = nullptr;
			if (TestTrue(TEXT("settings"), Session->TryGetObjectField(TEXT("settings"), SessionSettings)))
			{
				const UReprologSettings& Settings = *GetDefault<UReprologSettings>();
				TestEqual(TEXT("settings input_actions"), static_cast<int32>((*SessionSettings)->GetNumberField(TEXT("input_actions"))), Settings.RecordedInputActions.Num());
				TestEqual(TEXT("settings watched_values"), static_cast<int32>((*SessionSettings)->GetNumberField(TEXT("watched_values"))), Settings.WatchedPlayerValues.Num());
				TestEqual(TEXT("settings gameplay_effects"), (*SessionSettings)->GetBoolField(TEXT("gameplay_effects")), Settings.bLogGameplayEffects);
				TestEqual(TEXT("settings hitch_ms"), (*SessionSettings)->GetNumberField(TEXT("hitch_ms")), static_cast<double>(Settings.HitchThresholdMs));
				TestEqual(TEXT("settings key_names"), (*SessionSettings)->GetBoolField(TEXT("key_names")), GetDefault<UReprologEditorSettings>()->bRecordKeyNames);
			}
		}
		if (State->Streaming.IsValid())
		{
			State->Streaming->SetIsRequestingUnloadAndRemoval(true);
		}
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		const TSharedPtr<FJsonObject> Session = State->ReadSession();
		TestTrue(TEXT("pie after PIE"), Session.IsValid() && !Session->GetBoolField(TEXT("pie")));
		return true;
	}));

	// Second run: the app is already listening.
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(StreamLevel));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		State->Events.Reset();
		State->Writer.Reset();

		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *(State->Directory / FString::Printf(TEXT("seg-%u-0.jsonl"), FPlatformProcess::GetCurrentProcessId())));
		TArray<FString> Types;
		for (const FString& Line : Lines)
		{
			TSharedPtr<FJsonObject> Object;
			if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line), Object) && Object.IsValid())
			{
				AddInfo(Line);
				const FString Type = Object->GetStringField(TEXT("type"));
				Types.Add(Type);
				TestFalse(TEXT("Map has no PIE prefix"), Object->GetStringField(TEXT("map")).Contains(TEXT("UEDPIE")));
				if (Type.StartsWith(TEXT("level_")))
				{
					TestTrue(TEXT("Level name"), Object->GetStringField(TEXT("level")).Contains(TEXT("Entry")));
				}
			}
		}
		TestEqual(TEXT("Events"), FString::Join(Types, TEXT(",")), FString(TEXT("map_current,level_current,level_removed,map_end,map_start,level_added,level_removed,map_end")));
		IFileManager::Get().DeleteDirectory(*State->Directory, false, true);
		return true;
	}));
	return true;
}

#endif
