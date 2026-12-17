// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologInputRecorder.h"

#include "Dom/JsonObject.h"
#include "Editor.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "InputAction.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ReprologSettings.h"
#include "ReprologWriter.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	struct FInputTestState
	{
		FString Directory;
		TUniquePtr<FReprologWriter> Writer;
		TUniquePtr<FReprologInputRecorder> Recorder;
		TArray<TSoftObjectPtr<UInputAction>> SavedActions;
		TStrongObjectPtr<UInputAction> Jump;
		TStrongObjectPtr<UInputAction> Move;
		TStrongObjectPtr<UInputAction> Unlisted;
		int32 Frame = 0;
	};

	UInputAction* MakeAction(const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(GetTransientPackage(), Name, RF_Transient);
		Action->ValueType = Type;
		return Action;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologInputRecorderTest, "Reprolog.Input", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologInputRecorderTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FInputTestState> State = MakeShared<FInputTestState>();
	State->Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("ReprologInputTest"));
	IFileManager::Get().DeleteDirectory(*State->Directory, false, true);
	IFileManager::Get().MakeDirectory(*State->Directory, true);
	FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"app_pid\":1,\"updated_qpc\":%llu}"), FPlatformTime::Cycles64()), *(State->Directory / TEXT("listening.json")));

	State->Jump.Reset(MakeAction(TEXT("IA_ReprologTestJump"), EInputActionValueType::Boolean));
	State->Move.Reset(MakeAction(TEXT("IA_ReprologTestMove"), EInputActionValueType::Axis2D));
	State->Unlisted.Reset(MakeAction(TEXT("IA_ReprologTestUnlisted"), EInputActionValueType::Boolean));
	UReprologSettings* Settings = GetMutableDefault<UReprologSettings>();
	State->SavedActions = Settings->RecordedInputActions;
	Settings->RecordedInputActions = { State->Jump.Get(), State->Move.Get() };

	FReprologWriterConfig Config;
	Config.Directory = State->Directory;
	Config.ListeningTimeoutSeconds = 600.0;
	Config.SegmentSeconds = 600.0;
	State->Writer = MakeUnique<FReprologWriter>(Config, TEXT("{}"));
	State->Recorder = MakeUnique<FReprologInputRecorder>(*State->Writer);

	FAutomationEditorCommonUtils::CreateNewMap();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		// Both buttons are held for 20 frames. The stick moves a little every frame for 60 frames.
		const APlayerController* Player = GEditor->PlayWorld ? GEditor->PlayWorld->GetFirstPlayerController() : nullptr;
		UEnhancedInputLocalPlayerSubsystem* Input = Player ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player->GetLocalPlayer()) : nullptr;
		if (!TestNotNull(TEXT("Enhanced Input subsystem"), Input))
		{
			return true;
		}
		if (State->Frame < 20)
		{
			Input->InjectInputForAction(State->Jump.Get(), FInputActionValue(true), {}, {});
			Input->InjectInputForAction(State->Unlisted.Get(), FInputActionValue(true), {}, {});
		}
		Input->InjectInputForAction(State->Move.Get(), FInputActionValue(FVector2D(0.5, 0.01 * (State->Frame + 1))), {}, {});
		return ++State->Frame >= 60;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State]
	{
		State->Recorder.Reset();
		State->Writer.Reset();
		GetMutableDefault<UReprologSettings>()->RecordedInputActions = State->SavedActions;

		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *(State->Directory / FString::Printf(TEXT("seg-%u-0.jsonl"), FPlatformProcess::GetCurrentProcessId())));
		FString JumpEvents;
		TArray<FString> MoveEvents;
		double LastMoveTime = 0.0;
		double ShortestInterval = MAX_dbl;
		for (const FString& Line : Lines)
		{
			TSharedPtr<FJsonObject> Object;
			if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line), Object) || !Object.IsValid())
			{
				TestTrue(TEXT("Line parses: ") + Line, Line.IsEmpty());
				continue;
			}
			const FString Action = Object->GetStringField(TEXT("action"));
			const FString Event = Object->GetStringField(TEXT("event"));
			TestEqual(TEXT("kind"), Object->GetStringField(TEXT("kind")), FString(TEXT("input")));
			if (Action == TEXT("IA_ReprologTestJump"))
			{
				AddInfo(Line);
				JumpEvents += Event + (Object->GetBoolField(TEXT("value")) ? TEXT("+ ") : TEXT("- "));
			}
			else if (TestEqual(TEXT("Only listed actions are written"), Action, FString(TEXT("IA_ReprologTestMove"))))
			{
				// Value changes alone are at least 33 ms apart. A new state is written at once.
				const double Time = Object->GetNumberField(TEXT("q")) * FPlatformTime::GetSecondsPerCycle64();
				if (Event == TEXT("triggered") && MoveEvents.Num() > 0 && MoveEvents.Last() == Event)
				{
					ShortestInterval = FMath::Min(ShortestInterval, Time - LastMoveTime);
				}
				LastMoveTime = Time;
				MoveEvents.Add(Event);
				if (Event == TEXT("triggered"))
				{
					const TArray<TSharedPtr<FJsonValue>>& Value = Object->GetArrayField(TEXT("value"));
					TestTrue(TEXT("Axis value"), Value.Num() == 2 && Value[0]->AsNumber() == 0.5 && Value[1]->AsNumber() > 0.0);
				}
			}
		}
		TestEqual(TEXT("Button events"), JumpEvents, FString(TEXT("started+ triggered+ completed- ")));
		AddInfo(FString::Printf(TEXT("\"q\" %d lines for 60 frames of stick movement, %.1f ms apart or more"), MoveEvents.Num(), ShortestInterval * 1000.0));
		TestTrue(TEXT("Stick movement is written"), MoveEvents.Num() > 10);
		TestTrue(TEXT("Stick movement is written at most every 33 ms"), ShortestInterval > 0.0329);
		TestTrue(TEXT("Stick starts and completes"), MoveEvents.Num() > 0 && MoveEvents[0] == TEXT("started") && MoveEvents.Last() == TEXT("completed"));
		IFileManager::Get().DeleteDirectory(*State->Directory, false, true);
		return true;
	}));
	return true;
}

#endif
