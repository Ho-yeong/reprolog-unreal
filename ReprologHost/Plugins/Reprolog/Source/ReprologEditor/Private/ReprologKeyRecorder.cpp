// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologKeyRecorder.h"

#include "Editor.h"
#include "Engine/Console.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "ReprologEditorSettings.h"
#include "ReprologWorldFields.h"
#include "ReprologWriter.h"
#include "Styling/AppStyle.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SViewport.h"

#define LOCTEXT_NAMESPACE "ReprologKeyRecorder"

namespace
{
	/**
	 * The Play In Editor game whose viewport has this user's focus. The viewport itself, not a widget inside it: text boxes are widgets,
	 * so what is typed into them never gets past this check. The console has no widget and is checked separately.
	 */
	UWorld* FindRecordedWorld(FSlateApplication& Slate, uint32 User)
	{
		const TSharedPtr<SWidget> Focused = Slate.GetUserFocusedWidget(User);
		if (!Focused || !GEngine)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			const UGameViewportClient* Client = Context.GameViewport;
			if (Context.WorldType == EWorldType::PIE && World && Client && Client->GetGameViewportWidget() == Focused)
			{
				return Client->ViewportConsole && Client->ViewportConsole->ConsoleActive() ? nullptr : World;
			}
		}
		return nullptr;
	}

	class FKeyListener final : public IInputProcessor
	{
	public:
		explicit FKeyListener(FReprologKeyRecorder& InOwner) : Owner(InOwner) {}

		virtual void Tick(const float DeltaTime, FSlateApplication& Slate, TSharedRef<ICursor> Cursor) override
		{
			Owner.Tick(Slate);
		}

		virtual bool HandleKeyDownEvent(FSlateApplication& Slate, const FKeyEvent& Event) override
		{
			if (!Event.IsRepeat())
			{
				Owner.OnPressed(Slate, Event.GetKey(), Event.GetUserIndex());
			}
			return false;
		}

		virtual bool HandleKeyUpEvent(FSlateApplication& Slate, const FKeyEvent& Event) override
		{
			Owner.OnReleased(Event.GetKey(), Event.GetUserIndex());
			return false;
		}

		virtual bool HandleMouseButtonDownEvent(FSlateApplication& Slate, const FPointerEvent& Event) override
		{
			Owner.OnPressed(Slate, Event.GetEffectingButton(), Event.GetUserIndex());
			return false;
		}

		// Comes instead of the second press.
		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& Slate, const FPointerEvent& Event) override
		{
			Owner.OnPressed(Slate, Event.GetEffectingButton(), Event.GetUserIndex());
			return false;
		}

		virtual bool HandleMouseButtonUpEvent(FSlateApplication& Slate, const FPointerEvent& Event) override
		{
			Owner.OnReleased(Event.GetEffectingButton(), Event.GetUserIndex());
			return false;
		}

	private:
		FReprologKeyRecorder& Owner;
	};
}

FReprologKeyRecorder::FReprologKeyRecorder(FReprologWriter& InWriter)
	: Writer(InWriter)
{
	if (FSlateApplication::IsInitialized())
	{
		Listener = MakeShared<FKeyListener>(*this);
		FSlateApplication::Get().RegisterInputPreProcessor(Listener);
		PlayHandle = FEditorDelegates::PostPIEStarted.AddRaw(this, &FReprologKeyRecorder::ShowNotice);
	}
}

FReprologKeyRecorder::~FReprologKeyRecorder()
{
	FEditorDelegates::PostPIEStarted.Remove(PlayHandle);
	if (Listener && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(Listener);
	}
}

void FReprologKeyRecorder::ShowNotice(bool bIsSimulating)
{
	// The setting can come from a default file of the project, so the person at the keyboard may not know. Once per editor run is enough.
	if (bNoticeShown || !GetDefault<UReprologEditorSettings>()->bRecordKeyNames)
	{
		return;
	}
	bNoticeShown = true;
	FNotificationInfo Info(LOCTEXT("Notice", "Reprolog records key names in Play In Editor"));
	Info.SubText = LOCTEXT("NoticeDetails", "Only while the Reprolog app is running and the game has the focus.");
	Info.Image = FAppStyle::GetBrush("Icons.WarningWithColor");
	Info.ExpireDuration = 8.0f;
	Info.Hyperlink = FSimpleDelegate::CreateStatic(&UReprologEditorSettings::TurnOffKeyNames);
	Info.HyperlinkText = LOCTEXT("TurnOff", "Turn Off");
	FSlateNotificationManager::Get().AddNotification(Info);
}

void FReprologKeyRecorder::OnPressed(FSlateApplication& Slate, const FKey& Key, uint32 User)
{
	if (!Key.IsValid() || !GetDefault<UReprologEditorSettings>()->bRecordKeyNames || !Writer.IsListening()
		|| HeldKeys.ContainsByPredicate([&](const FHeldKey& Held) { return Held.Key == Key && Held.User == User; }))
	{
		return;
	}
	if (UWorld* World = FindRecordedWorld(Slate, User))
	{
		Write(HeldKeys.Add_GetRef({ Key, User, World }), TEXT("pressed"));
	}
}

void FReprologKeyRecorder::OnReleased(const FKey& Key, uint32 User)
{
	// Only keys whose press was written.
	const int32 Index = HeldKeys.IndexOfByPredicate([&](const FHeldKey& Held) { return Held.Key == Key && Held.User == User; });
	if (Index != INDEX_NONE)
	{
		Write(HeldKeys[Index], TEXT("released"));
		HeldKeys.RemoveAt(Index);
	}
}

void FReprologKeyRecorder::Tick(FSlateApplication& Slate)
{
	for (int32 Index = HeldKeys.Num() - 1; Index >= 0; --Index)
	{
		const FHeldKey& Held = HeldKeys[Index];
		if (!Held.World.IsValid() || !Slate.IsActive() || FindRecordedWorld(Slate, Held.User) != Held.World)
		{
			Write(Held, TEXT("canceled"));
			HeldKeys.RemoveAt(Index);
		}
	}
}

void FReprologKeyRecorder::Write(const FHeldKey& Held, const TCHAR* Event) const
{
	const UWorld* World = Held.World.Get();
	if (!World || !GetDefault<UReprologEditorSettings>()->bRecordKeyNames)
	{
		return;
	}
	Writer.AddEvent(EReprologEventKind::Input, [&](FReprologJsonWriter& Json)
	{
		Json.WriteValue(TEXT("key"), Held.Key.ToString());
		Json.WriteValue(TEXT("event"), FString(Event));
		ReprologWorld::WriteFields(Json, *World);
		Json.WriteValue(TEXT("frame"), static_cast<int64>(GFrameCounter));
	});
}

#undef LOCTEXT_NAMESPACE
