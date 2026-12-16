// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologInputRecorder.h"

#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedPlayerInput.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "InputAction.h"
#include "Misc/CoreDelegates.h"
#include "ReprologLog.h"
#include "ReprologProfile.h"
#include "ReprologSettings.h"
#include "ReprologWorldFields.h"
#include "ReprologWriter.h"
#include "UObject/Package.h"

namespace
{
	// An analog value can change every frame. Changes of the value alone are written at most this often.
	constexpr double ValueIntervalMs = 33.0;

	// GetValue() returns zero unless the action is triggered. The protected member holds the value in every state.
	struct FActionInstanceAccess : FInputActionInstance
	{
		static const FInputActionValue& GetRawValue(const FInputActionInstance& Instance)
		{
			return Instance.*(&FActionInstanceAccess::Value);
		}
	};

	struct FActionState
	{
		ETriggerEvent Event = ETriggerEvent::None;
		FVector Value = FVector::ZeroVector;
		uint64 WriteCycles = 0;
	};

	const TCHAR* EventToString(ETriggerEvent Event)
	{
		switch (Event)
		{
		case ETriggerEvent::Started: return TEXT("started");
		case ETriggerEvent::Ongoing: return TEXT("ongoing");
		case ETriggerEvent::Triggered: return TEXT("triggered");
		case ETriggerEvent::Canceled: return TEXT("canceled");
		default: return TEXT("completed");
		}
	}

	void WriteActionValue(FReprologJsonWriter& Json, EInputActionValueType Type, const FVector& Value)
	{
		switch (Type)
		{
		case EInputActionValueType::Boolean:
			Json.WriteValue(TEXT("value"), !Value.IsZero());
			break;
		case EInputActionValueType::Axis1D:
			ReprologWorld::WriteNumber(Json, TEXT("value"), Value.X, 3);
			break;
		default:
			Json.WriteArrayStart(TEXT("value"));
			for (int32 Axis = 0; Axis < (Type == EInputActionValueType::Axis2D ? 2 : 3); ++Axis)
			{
				Json.WriteRawJSONValue(ReprologWorld::NumberToJson(Value[Axis], 3));
			}
			Json.WriteArrayEnd();
			break;
		}
	}
}

FReprologInputRecorder::FReprologInputRecorder(FReprologWriter& InWriter)
	: Writer(InWriter)
{
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FReprologInputRecorder::Tick), 0.1f);
	// At exit the engine destroys all objects before it shuts this module down. The components must be released before that.
	ExitHandle = FCoreDelegates::OnEnginePreExit.AddRaw(this, &FReprologInputRecorder::Stop);
}

FReprologInputRecorder::~FReprologInputRecorder()
{
	FCoreDelegates::OnEnginePreExit.Remove(ExitHandle);
	Stop();
}

void FReprologInputRecorder::Stop()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	UnbindAll();
}

bool FReprologInputRecorder::Tick(float DeltaSeconds)
{
	CSV_SCOPED_TIMING_STAT(Reprolog, Input);
	if (!Writer.IsListening() || !GEngine || GetDefault<UReprologSettings>()->RecordedInputActions.IsEmpty())
	{
		UnbindAll();
		return true;
	}

	Bindings.RemoveAll([](const FPlayerBinding& Binding) { return !Binding.Player.IsValid(); });
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		const UWorld* World = Context.World();
		if (!ReprologWorld::IsRecorded(World) || !World->HasBegunPlay())
		{
			continue;
		}
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* Player = It->Get();
			if (Player && Player->IsLocalController() && Cast<UEnhancedPlayerInput>(Player->PlayerInput)
				&& !Bindings.ContainsByPredicate([Player](const FPlayerBinding& Binding) { return Binding.Player == Player; }))
			{
				BindPlayer(*Player);
			}
		}
	}
	return true;
}

void FReprologInputRecorder::BindPlayer(APlayerController& Player)
{
	// Not owned by the player controller, so that game code searching for its input component does not find this one.
	UEnhancedInputComponent* Component = NewObject<UEnhancedInputComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	Component->bBlockInput = false;
	Component->Priority = TNumericLimits<int32>::Max();
	for (const TSoftObjectPtr<UInputAction>& Setting : GetDefault<UReprologSettings>()->RecordedInputActions)
	{
		if (const UInputAction* Action = Setting.LoadSynchronous())
		{
			BindAction(*Component, Player, *Action);
		}
		else if (!Setting.IsNull() && !MissingActions.Contains(Setting.ToSoftObjectPath()))
		{
			MissingActions.Add(Setting.ToSoftObjectPath());
			UE_LOG(LogReprolog, Warning, TEXT("Input Action %s was not found and is not recorded."), *Setting.ToString());
		}
	}
	Player.PushInputComponent(Component);
	Bindings.Add({ &Player, TStrongObjectPtr<UEnhancedInputComponent>(Component) });
}

void FReprologInputRecorder::BindAction(UEnhancedInputComponent& Component, const APlayerController& Player, const UInputAction& Action) const
{
	const TSharedRef<FActionState> State = MakeShared<FActionState>();
	const TWeakObjectPtr<const APlayerController> WeakPlayer = &Player;
	for (const ETriggerEvent Event : { ETriggerEvent::Started, ETriggerEvent::Ongoing, ETriggerEvent::Triggered, ETriggerEvent::Canceled, ETriggerEvent::Completed })
	{
		// The component is removed in UnbindAll, before this object is destroyed.
		Component.BindActionInstanceLambda(&Action, Event, [this, State, WeakPlayer, Event](const FInputActionInstance& Instance)
		{
			CSV_SCOPED_TIMING_STAT(Reprolog, Input);
			const FInputActionValue& ActionValue = FActionInstanceAccess::GetRawValue(Instance);
			const FVector Value = ActionValue.Get<FVector>();
			const uint64 Now = FPlatformTime::Cycles64();
			if (Event == State->Event && (Value == State->Value || FPlatformTime::ToMilliseconds64(Now - State->WriteCycles) < ValueIntervalMs))
			{
				return;
			}
			State->Event = Event;
			State->Value = Value;
			State->WriteCycles = Now;

			const APlayerController* Controller = WeakPlayer.Get();
			const UInputAction* SourceAction = Instance.GetSourceAction();
			if (!Controller || !SourceAction)
			{
				return;
			}
			Writer.AddEvent(EReprologEventKind::Input, [&](FReprologJsonWriter& Json)
			{
				Json.WriteValue(TEXT("action"), SourceAction->GetOutermost() == GetTransientPackage() ? SourceAction->GetName() : SourceAction->GetOutermost()->GetName());
				Json.WriteValue(TEXT("event"), EventToString(Event));
				WriteActionValue(Json, ActionValue.GetValueType(), Value);
				ReprologWorld::WriteFields(Json, *Controller->GetWorld());
				Json.WriteValue(TEXT("frame"), static_cast<int64>(GFrameCounter));
				const ULocalPlayer* LocalPlayer = Controller->GetLocalPlayer();
				Json.WriteValue(TEXT("player"), LocalPlayer ? LocalPlayer->GetLocalPlayerIndex() : 0);
			});
		});
	}
}

void FReprologInputRecorder::UnbindAll()
{
	for (const FPlayerBinding& Binding : Bindings)
	{
		if (APlayerController* Player = Binding.Player.Get())
		{
			Player->PopInputComponent(Binding.Component.Get());
		}
		Binding.Component->ClearActionBindings();
	}
	Bindings.Reset();
}
