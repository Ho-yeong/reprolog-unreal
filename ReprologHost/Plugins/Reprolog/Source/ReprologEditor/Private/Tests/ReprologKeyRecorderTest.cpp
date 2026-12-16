// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologKeyRecorder.h"

#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/Console.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ReprologEditorSettings.h"
#include "ReprologWriter.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/SViewport.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	struct FKeyTestState
	{
		FString Directory;
		TUniquePtr<FReprologWriter> Writer;
		TUniquePtr<FReprologKeyRecorder> Recorder;
		bool bSavedSetting = false;
	};

	void SendKey(const FKey& Key, bool bDown, bool bRepeat = false)
	{
		const FKeyEvent Event(Key, FModifierKeysState(), 0, bRepeat, 0, 0);
		if (bDown)
		{
			FSlateApplication::Get().ProcessKeyDownEvent(Event);
		}
		else
		{
			FSlateApplication::Get().ProcessKeyUpEvent(Event);
		}
	}

	void TapKey(const FKey& Key)
	{
		SendKey(Key, true);
		SendKey(Key, false);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologKeyRecorderTest, "Reprolog.Keys", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologKeyRecorderTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FKeyTestState> State = MakeShared<FKeyTestState>();
	State->Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("ReprologKeyTest"));
	IFileManager::Get().DeleteDirectory(*State->Directory, false, true);
	IFileManager::Get().MakeDirectory(*State->Directory, true);
	FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"app_pid\":1,\"updated_qpc\":%llu}"), FPlatformTime::Cycles64()), *(State->Directory / TEXT("listening.json")));
	UReprologEditorSettings* Settings = GetMutableDefault<UReprologEditorSettings>();
	State->bSavedSetting = Settings->bRecordKeyNames;
	Settings->bRecordKeyNames = false;

	FReprologWriterConfig Config;
	Config.Directory = State->Directory;
	Config.ListeningTimeoutSeconds = 600.0;
	Config.SegmentSeconds = 600.0;
	State->Writer = MakeUnique<FReprologWriter>(Config, TEXT("{}"));
	State->Recorder = MakeUnique<FReprologKeyRecorder>(*State->Writer);

	FAutomationEditorCommonUtils::CreateNewMap();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State, Settings]
	{
		UGameViewportClient* Client = GEditor->PlayWorld ? GEditor->PlayWorld->GetGameViewport() : nullptr;
		const TSharedPtr<SViewport> Viewport = Client ? Client->GetGameViewportWidget() : nullptr;
		if (!TestTrue(TEXT("Game is running"), Viewport.IsValid()) || !TestTrue(TEXT("App is listening"), State->Writer->IsListening()))
		{
			return true;
		}
		FSlateApplication& Slate = FSlateApplication::Get();

		// Off: nothing is written.
		Slate.SetAllUserFocus(Viewport);
		TapKey(EKeys::A);

		Settings->bRecordKeyNames = true;
		SendKey(EKeys::W, true);
		SendKey(EKeys::W, true, true);
		SendKey(EKeys::W, false);
		TapKey(EKeys::Gamepad_FaceButton_Bottom);

		// Another editor window has the focus.
		Slate.ClearAllUserFocus();
		TapKey(EKeys::B);

		// A text box in the game has the focus.
		const TSharedRef<SEditableTextBox> TextBox = SNew(SEditableTextBox);
		Client->AddViewportWidgetContent(TextBox);
		Slate.Tick();
		Slate.SetAllUserFocus(TextBox);
		TestTrue(TEXT("The text box is inside the viewport and has the focus"), Viewport->HasFocusedDescendants());
		TapKey(EKeys::C);
		Client->RemoveViewportWidgetContent(TextBox);

		// The console is open. The viewport keeps the focus.
		Slate.SetAllUserFocus(Viewport);
		if (TestNotNull(TEXT("Console"), Client->ViewportConsole.Get()))
		{
			Client->ViewportConsole->FakeGotoState(TEXT("Typing"));
			TestTrue(TEXT("Console is open"), Client->ViewportConsole->ConsoleActive());
			TapKey(EKeys::D);
			Client->ViewportConsole->FakeGotoState(NAME_None);
		}

		// The focus leaves while the key is down.
		Slate.SetAllUserFocus(Viewport);
		SendKey(EKeys::E, true);
		Slate.ClearAllUserFocus();
		State->Recorder->Tick(Slate);
		SendKey(EKeys::E, false);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, State, Settings]
	{
		State->Recorder.Reset();
		State->Writer.Reset();
		Settings->bRecordKeyNames = State->bSavedSetting;

		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *(State->Directory / FString::Printf(TEXT("seg-%u-0.jsonl"), FPlatformProcess::GetCurrentProcessId())));
		FString Keys;
		for (const FString& Line : Lines)
		{
			TSharedPtr<FJsonObject> Object;
			if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line), Object) && Object.IsValid())
			{
				AddInfo(Line);
				TestEqual(TEXT("kind"), Object->GetStringField(TEXT("kind")), FString(TEXT("input")));
				TestTrue(TEXT("map"), Object->HasField(TEXT("map")));
				Keys += Object->GetStringField(TEXT("key")) + TEXT(" ") + Object->GetStringField(TEXT("event")) + TEXT(", ");
			}
		}
		TestEqual(TEXT("Only keys pressed in the game"), Keys, FString(TEXT("W pressed, W released, Gamepad_FaceButton_Bottom pressed, Gamepad_FaceButton_Bottom released, E pressed, E canceled, ")));
		IFileManager::Get().DeleteDirectory(*State->Directory, false, true);
		return true;
	}));
	return true;
}

#endif
