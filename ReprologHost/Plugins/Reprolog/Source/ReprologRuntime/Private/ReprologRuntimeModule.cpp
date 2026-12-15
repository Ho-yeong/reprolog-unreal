// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ReprologInputRecorder.h"
#include "ReprologLog.h"
#include "ReprologSampler.h"
#include "ReprologSession.h"
#include "ReprologWorldEvents.h"
#include "ReprologWriter.h"

DEFINE_LOG_CATEGORY(LogReprolog);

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
	}

	virtual void ShutdownModule() override
	{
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
	FDelegateHandle CrashHandle;
};

IMPLEMENT_MODULE(FReprologRuntimeModule, ReprologRuntime)
