// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "GameDelegates.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ReprologBookmarker.h"
#include "ReprologEventLog.h"
#include "ReprologInputRecorder.h"
#include "ReprologLog.h"
#include "ReprologNodeLibrary.h"
#include "ReprologProfile.h"
#include "ReprologSampler.h"
#include "ReprologSession.h"
#include "ReprologValueWatcher.h"
#include "ReprologWorldEvents.h"
#include "ReprologWriter.h"

DEFINE_LOG_CATEGORY(LogReprolog);
CSV_DEFINE_CATEGORY(Reprolog, true);

namespace
{
	TUniquePtr<FReprologWriter> GReprologWriter;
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
		GReprologWriter = MakeUnique<FReprologWriter>(Config, BuildReprologSessionJson(false));
		CrashHandle = FCoreDelegates::OnHandleSystemError.AddRaw(GReprologWriter.Get(), &FReprologWriter::FlushOnCrash);
		WorldEvents = MakeUnique<FReprologWorldEvents>(*GReprologWriter);
		InputRecorder = MakeUnique<FReprologInputRecorder>(*GReprologWriter);
		Sampler = MakeUnique<FReprologSampler>(*GReprologWriter);
		EventLog = NewObject<UReprologEventLog>();
		EventLog->AddToRoot();
		EventLog->Start();
		ValueWatcher = NewObject<UReprologValueWatcher>();
		ValueWatcher->AddToRoot();
		ValueWatcher->Start();
		Bookmarker = MakeUnique<FReprologBookmarker>(*GReprologWriter, *ValueWatcher);
		// Context values belong to one play session.
		EndPlayHandle = FGameDelegates::Get().GetEndPlayMapDelegate().AddStatic(&UReprologNodeLibrary::ClearContexts);

		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("Reprolog"));
		UE_LOG(LogReprolog, Display, TEXT("Reprolog %s loaded. Events are written to %s while the Reprolog app is running."), Plugin ? *Plugin->GetDescriptor().VersionName : TEXT(""), *Config.Directory);
	}

	virtual void ShutdownModule() override
	{
		FGameDelegates::Get().GetEndPlayMapDelegate().Remove(EndPlayHandle);
		Bookmarker.Reset();
		// At exit the engine has already destroyed all objects.
		if (EventLog && UObjectInitialized())
		{
			EventLog->Stop();
			EventLog->RemoveFromRoot();
			ValueWatcher->Stop();
			ValueWatcher->RemoveFromRoot();
		}
		EventLog = nullptr;
		ValueWatcher = nullptr;
		InputRecorder.Reset();
		Sampler.Reset();
		WorldEvents.Reset();
		FCoreDelegates::OnHandleSystemError.Remove(CrashHandle);
		GReprologWriter.Reset();
	}

private:
	TUniquePtr<FReprologWorldEvents> WorldEvents;
	TUniquePtr<FReprologSampler> Sampler;
	TUniquePtr<FReprologInputRecorder> InputRecorder;
	TUniquePtr<FReprologBookmarker> Bookmarker;
	UReprologEventLog* EventLog = nullptr;
	UReprologValueWatcher* ValueWatcher = nullptr;
	FDelegateHandle CrashHandle;
	FDelegateHandle EndPlayHandle;
};

IMPLEMENT_MODULE(FReprologRuntimeModule, ReprologRuntime)
