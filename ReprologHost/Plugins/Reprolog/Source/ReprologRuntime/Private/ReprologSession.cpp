// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologSession.h"

#include "CoreGlobals.h"
#include "GeneralProjectSettings.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/App.h"
#include "Misc/EngineVersion.h"
#include "ReprologSettings.h"
#include "ReprologWriter.h"

namespace
{
	TFunction<bool()> GKeyNamesQuery;

	// Kinds of information this version of the plugin writes.
	const TCHAR* const SessionFeatures[] = { TEXT("map"), TEXT("streaming"), TEXT("sample"), TEXT("hitch"), TEXT("input"), TEXT("event"), TEXT("context"), TEXT("value"), TEXT("gameplay_effect"), TEXT("bookmark"),
#if WITH_EDITOR
		TEXT("key"),
#endif
	};

	// Settings that change what a player sees or how fast the game runs.
	const TCHAR* const SessionCVars[] = {
		TEXT("sg.ViewDistanceQuality"), TEXT("sg.AntiAliasingQuality"), TEXT("sg.ShadowQuality"), TEXT("sg.GlobalIlluminationQuality"),
		TEXT("sg.ReflectionQuality"), TEXT("sg.PostProcessQuality"), TEXT("sg.TextureQuality"), TEXT("sg.EffectsQuality"),
		TEXT("sg.FoliageQuality"), TEXT("sg.ShadingQuality"),
		TEXT("r.ScreenPercentage"), TEXT("r.VSync"), TEXT("t.MaxFPS")
	};
}

FString BuildReprologSessionJson(bool bPlayInEditor)
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("Reprolog"));

	FString Text;
	const TSharedRef<FReprologJsonWriter> Json = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
	Json->WriteObjectStart();
	Json->WriteValue(TEXT("format_v"), 1);
	Json->WriteObjectStart(TEXT("plugin"));
	Json->WriteValue(TEXT("name"), TEXT("Reprolog"));
	Json->WriteValue(TEXT("version"), Plugin ? Plugin->GetDescriptor().VersionName : FString());
	Json->WriteObjectEnd();
	Json->WriteValue(TEXT("engine"), FEngineVersion::Current().ToString());
	Json->WriteValue(TEXT("engine_family"), TEXT("unreal"));
	// Positions are in centimeters with Z up, in a left-handed frame.
	Json->WriteObjectStart(TEXT("space"));
	Json->WriteValue(TEXT("unit"), TEXT("cm"));
	Json->WriteValue(TEXT("up"), TEXT("z"));
	Json->WriteValue(TEXT("handed"), TEXT("left"));
	Json->WriteObjectEnd();
	Json->WriteObjectStart(TEXT("project"));
	Json->WriteValue(TEXT("name"), FString(FApp::GetProjectName()));
	Json->WriteValue(TEXT("id"), GetDefault<UGeneralProjectSettings>()->ProjectID.ToString());
	Json->WriteObjectEnd();
	Json->WriteValue(TEXT("pid"), static_cast<int64>(FPlatformProcess::GetCurrentProcessId()));
	Json->WriteValue(TEXT("qpc_freq"), static_cast<int64>(FMath::RoundToInt64(1.0 / FPlatformTime::GetSecondsPerCycle64())));
	Json->WriteValue(TEXT("build"), FString(LexToString(FApp::GetBuildConfiguration())));
	Json->WriteValue(TEXT("pie"), bPlayInEditor);
	Json->WriteValue(TEXT("editor"), static_cast<bool>(GIsEditor));
	// Lets the app tell an empty record from one that was not set up.
	const UReprologSettings& Settings = *GetDefault<UReprologSettings>();
	Json->WriteObjectStart(TEXT("settings"));
	Json->WriteValue(TEXT("input_actions"), Settings.RecordedInputActions.Num());
	Json->WriteValue(TEXT("watched_values"), Settings.WatchedPlayerValues.Num());
	Json->WriteValue(TEXT("gameplay_effects"), Settings.bLogGameplayEffects);
	Json->WriteValue(TEXT("hitch_ms"), Settings.HitchThresholdMs);
	Json->WriteValue(TEXT("key_names"), GKeyNamesQuery && GKeyNamesQuery());
	Json->WriteObjectEnd();
	Json->WriteArrayStart(TEXT("features"));
	for (const TCHAR* Feature : SessionFeatures)
	{
		Json->WriteValue(FString(Feature));
	}
	Json->WriteArrayEnd();
	Json->WriteObjectStart(TEXT("cvars"));
	for (const TCHAR* Name : SessionCVars)
	{
		if (const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name, false))
		{
			Json->WriteValue(FString(Name), Variable->GetString());
		}
	}
	Json->WriteObjectEnd();
	Json->WriteObjectEnd();
	Json->Close();
	return Text;
}

void SetReprologKeyNamesQuery(TFunction<bool()> Query)
{
	GKeyNamesQuery = MoveTemp(Query);
}
