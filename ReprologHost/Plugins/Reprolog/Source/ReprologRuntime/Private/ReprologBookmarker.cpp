// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologBookmarker.h"

#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GeneralProjectSettings.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "ReprologBookmark.h"
#include "ReprologLog.h"
#include "ReprologNodeLibrary.h"
#include "ReprologProfile.h"
#include "ReprologSettings.h"
#include "ReprologValueWatcher.h"
#include "ReprologWorldFields.h"
#include "ReprologWriter.h"
#include "RHI.h"
#include "UnrealClient.h"
#include "Widgets/SViewport.h"

namespace
{
	// The game whose viewport, or a widget inside it, has the keyboard focus. Null while the user works in an editor window.
	UWorld* FindFocusedWorld()
	{
		if (GEngine)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				UWorld* World = Context.World();
				const TSharedPtr<SViewport> Viewport = Context.GameViewport ? Context.GameViewport->GetGameViewportWidget() : nullptr;
				if (Viewport && ReprologWorld::IsRecorded(World) && (Viewport->HasAnyUserFocus().IsSet() || Viewport->HasFocusedDescendants()))
				{
					return World;
				}
			}
		}
		return nullptr;
	}

	// Receives the keys of this application only. Compares them with the bookmark key and keeps nothing.
	class FBookmarkKeyListener final : public IInputProcessor
	{
	public:
		explicit FBookmarkKeyListener(FReprologBookmarker& InOwner) : Owner(InOwner) {}

		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override
		{
			if (!Event.IsRepeat())
			{
				OnPressed(Event.GetKey(), Event);
			}
			return false;
		}

		virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& Event) override
		{
			OnPressed(Event.GetEffectingButton(), Event);
			return false;
		}

	private:
		void OnPressed(const FKey& Key, const FInputEvent& Event) const
		{
			// With a modifier it is another shortcut.
			const bool bModified = Event.IsControlDown() || Event.IsAltDown() || Event.IsShiftDown() || Event.IsCommandDown();
			if (Key == GetDefault<UReprologSettings>()->BookmarkKey && Key.IsValid() && (!bModified || Key.IsModifierKey()))
			{
				if (UWorld* World = FindFocusedWorld())
				{
					Owner.Request(*World);
				}
			}
		}

		FReprologBookmarker& Owner;
	};
}

FReprologBookmarker::FReprologBookmarker(FReprologWriter& InWriter, const UReprologValueWatcher& InValueWatcher)
	: Writer(InWriter)
	, ValueWatcher(InValueWatcher)
{
	if (FSlateApplication::IsInitialized())
	{
		KeyListener = MakeShared<FBookmarkKeyListener>(*this);
		FSlateApplication::Get().RegisterInputPreProcessor(KeyListener);
		// The PNG is compressed on a worker thread, which cannot load a module.
		FModuleManager::Get().LoadModule(TEXT("ImageWrapper"));
	}
	Command = IConsoleManager::Get().RegisterConsoleCommand(TEXT("Reprolog.Bookmark"), TEXT("Saves a bug bookmark: map, position, game time, player values and a screenshot."),
		FConsoleCommandWithWorldDelegate::CreateLambda([this](UWorld* World)
		{
			if (ReprologWorld::IsRecorded(World))
			{
				Request(*World);
			}
			else
			{
				UE_LOG(LogReprolog, Warning, TEXT("Reprolog.Bookmark needs a running game."));
			}
		}));
}

FReprologBookmarker::~FReprologBookmarker()
{
	IConsoleManager::Get().UnregisterConsoleObject(Command);
	FTSTicker::GetCoreTicker().RemoveTicker(FinishHandle);
	if (KeyListener && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(KeyListener);
	}
	if (ImageTask.IsValid())
	{
		ImageTask.Wait();
	}
}

void FReprologBookmarker::Request(UWorld& World)
{
	const FDateTime Now = FDateTime::Now();
	FReprologBookmark Bookmark;
	Bookmark.Id = Now.ToString(TEXT("%Y%m%d-%H%M%S-%s"));
	if (Bookmark.Id == LastId)
	{
		return;
	}
	LastId = Bookmark.Id;
	Bookmark.CreatedUtc = FDateTime::UtcNow();
	Bookmark.Cycles = FPlatformTime::Cycles64();
	Bookmark.Map = ReprologWorld::GetPackageName(World);
	Bookmark.GameTime = World.GetTimeSeconds();
	Bookmark.Frame = static_cast<int64>(GFrameCounter);
	Bookmark.Engine = FEngineVersion::Current().ToString();
	Bookmark.Build = LexToString(FApp::GetBuildConfiguration());
	Bookmark.ProjectVersion = GetDefault<UGeneralProjectSettings>()->ProjectVersion;
	Bookmark.Contexts = UReprologNodeLibrary::GetContexts();
	if (const APlayerController* Player = GEngine->GetFirstLocalPlayerController(&World))
	{
		Player->GetPlayerViewPoint(Bookmark.CameraLocation, Bookmark.CameraRotation);
		if (Player->PlayerCameraManager)
		{
			Bookmark.CameraFov = Player->PlayerCameraManager->GetFOVAngle();
		}
		if (const APawn* Pawn = Player->GetPawn())
		{
			Bookmark.PawnClass = Pawn->GetClass()->GetPathName();
			Bookmark.PawnLocation = Pawn->GetActorLocation();
			Bookmark.PawnRotation = Pawn->GetActorRotation();
			Bookmark.Values = ValueWatcher.ReadValues(*Pawn);
		}
	}

	// Drawing the window for the screenshot is not allowed while Slate handles a key.
	FinishHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Bookmark, WeakWorld = TWeakObjectPtr<UWorld>(&World)](float) mutable
	{
		Finish(Bookmark, WeakWorld.Get());
		return false;
	}));
}

void FReprologBookmarker::Finish(FReprologBookmark& Bookmark, UWorld* World)
{
	CSV_SCOPED_TIMING_STAT(Reprolog, Bookmark);
	const FString Directory = FReprologBookmark::GetDirectory();
	const FString ImageName = Bookmark.Id + TEXT(".png");
	if (World && TakeScreenshot(*World, Directory / ImageName))
	{
		Bookmark.Screenshot = ImageName;
	}
	const bool bSaved = Bookmark.Save(Directory);
	if (bSaved)
	{
		UE_LOG(LogReprolog, Display, TEXT("Bookmark saved: %s at %s (%s)"), *(Directory / Bookmark.Id + TEXT(".json")), *Bookmark.Map, *Bookmark.GetBugItGo());
		Writer.AddEvent(EReprologEventKind::Engine, [&Bookmark](FReprologJsonWriter& Json)
		{
			Json.WriteValue(TEXT("type"), TEXT("bookmark"));
			Json.WriteValue(TEXT("id"), Bookmark.Id);
			Json.WriteValue(TEXT("map"), Bookmark.Map);
			Json.WriteValue(TEXT("frame"), Bookmark.Frame);
		});
	}
	else
	{
		UE_LOG(LogReprolog, Warning, TEXT("Bookmark was not saved. Cannot write to %s"), *Directory);
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(INDEX_NONE, 2.0f, bSaved ? FColor::Green : FColor::Red, bSaved ? TEXT("Reprolog: bookmark saved") : TEXT("Reprolog: bookmark was not saved. See the log."));
	}
}

bool FReprologBookmarker::TakeScreenshot(const UWorld& World, const FString& File)
{
	const UGameViewportClient* Client = World.GetGameViewport();
	const TSharedPtr<SViewport> Viewport = Client ? Client->GetGameViewportWidget() : nullptr;
	if (!Viewport || !FSlateApplication::IsInitialized() || !FApp::CanEverRender() || GUsingNullRHI)
	{
		return false;
	}
	TArray<FColor> Pixels;
	FIntVector Size = FIntVector::ZeroValue;
	const bool bTaken = FSlateApplication::Get().TakeScreenshot(Viewport.ToSharedRef(), Pixels, Size);
	// Slate draws nothing while the window is hidden. The game's own image is still there, without its UI.
	if (!bTaken || Size.X <= 0 || Size.Y <= 0 || Pixels.Num() < static_cast<int64>(Size.X) * Size.Y)
	{
		FViewport* GameImage = Client->Viewport;
		Size = GameImage ? FIntVector(GameImage->GetSizeXY().X, GameImage->GetSizeXY().Y, 0) : FIntVector::ZeroValue;
		if (Size.X <= 0 || Size.Y <= 0 || !GetViewportScreenShot(GameImage, Pixels) || Pixels.Num() != Size.X * Size.Y)
		{
			return false;
		}
	}
	Pixels.SetNum(Size.X * Size.Y);
	if (ImageTask.IsValid())
	{
		ImageTask.Wait();
	}
	ImageTask = Async(EAsyncExecution::ThreadPool, [Pixels = MoveTemp(Pixels), Size, File]() mutable
	{
		for (FColor& Pixel : Pixels)
		{
			Pixel.A = 255;
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
		// Moved into place when complete, so that the bookmark window never reads half a file.
		const FString TempFile = File + TEXT(".tmp");
		if (Png.IsEmpty() || !FFileHelper::SaveArrayToFile(Png, *TempFile) || !IFileManager::Get().Move(*File, *TempFile))
		{
			UE_LOG(LogReprolog, Warning, TEXT("Screenshot was not saved: %s"), *File);
		}
	});
	return true;
}
