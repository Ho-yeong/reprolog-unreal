// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "GeneralProjectSettings.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "Misc/EngineVersion.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ReprologLog.h"
#include "ReprologWriter.h"

DEFINE_LOG_CATEGORY(LogReprolog);

namespace
{
	TUniquePtr<FReprologWriter> GReprologWriter;

	FString BuildSessionJson()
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
		Json->WriteObjectStart(TEXT("project"));
		Json->WriteValue(TEXT("name"), FString(FApp::GetProjectName()));
		Json->WriteValue(TEXT("id"), GetDefault<UGeneralProjectSettings>()->ProjectID.ToString());
		Json->WriteObjectEnd();
		Json->WriteValue(TEXT("pid"), static_cast<int64>(FPlatformProcess::GetCurrentProcessId()));
		Json->WriteValue(TEXT("qpc_freq"), static_cast<int64>(FMath::RoundToInt64(1.0 / FPlatformTime::GetSecondsPerCycle64())));
		Json->WriteValue(TEXT("build"), FString(LexToString(FApp::GetBuildConfiguration())));
		Json->WriteObjectEnd();
		Json->Close();
		return Text;
	}
}

FReprologWriter* FReprologWriter::Get()
{
	return GReprologWriter.Get();
}

class FReprologRuntimeModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		if (IsRunningCommandlet())
		{
			return;
		}
		FReprologWriterConfig Config;
		Config.Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Reprolog"));
		GReprologWriter = MakeUnique<FReprologWriter>(Config, BuildSessionJson());
		CrashHandle = FCoreDelegates::OnHandleSystemError.AddRaw(GReprologWriter.Get(), &FReprologWriter::FlushOnCrash);
	}

	virtual void ShutdownModule() override
	{
		FCoreDelegates::OnHandleSystemError.Remove(CrashHandle);
		GReprologWriter.Reset();
	}

private:
	FDelegateHandle CrashHandle;
};

IMPLEMENT_MODULE(FReprologRuntimeModule, ReprologRuntime)
