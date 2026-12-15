// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologWriter.h"

#include "Dom/JsonObject.h"
#include "HAL/Event.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/RunnableThread.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "ReprologLog.h"
#include "Serialization/JsonSerializer.h"

#include "Windows/AllowWindowsPlatformTypes.h"
#include "Windows/WindowsHWrapper.h"
#include "Windows/HideWindowsPlatformTypes.h"

namespace
{
	uint64 SecondsToCycles(double Seconds)
	{
		return static_cast<uint64>(Seconds / FPlatformTime::GetSecondsPerCycle64());
	}

	const TCHAR* KindToString(EReprologEventKind Kind)
	{
		switch (Kind)
		{
		case EReprologEventKind::Input: return TEXT("input");
		case EReprologEventKind::Sample: return TEXT("sample");
		default: return TEXT("engine");
		}
	}

	enum class EReadResult : uint8 { Ok, Missing, Failed };

	// Shares delete access, so that the app can replace the file while it is being read here.
	EReadResult ReadSharedFile(const FString& Path, FString& OutText)
	{
		const HANDLE File = ::CreateFileW(*Path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (File == INVALID_HANDLE_VALUE)
		{
			const ::DWORD Error = ::GetLastError();
			return Error == ERROR_FILE_NOT_FOUND || Error == ERROR_PATH_NOT_FOUND ? EReadResult::Missing : EReadResult::Failed;
		}
		uint8 Buffer[4096];
		::DWORD BytesRead = 0;
		const bool bRead = ::ReadFile(File, Buffer, sizeof(Buffer), &BytesRead, nullptr) != 0;
		::CloseHandle(File);
		if (!bRead)
		{
			return EReadResult::Failed;
		}
		FFileHelper::BufferToString(OutText, Buffer, static_cast<int32>(BytesRead));
		return EReadResult::Ok;
	}
}

FReprologWriter::FReprologWriter(const FReprologWriterConfig& InConfig, const FString& InSessionJson)
	: Config(InConfig)
	, SessionJson(InSessionJson)
	, ProcessId(FPlatformProcess::GetCurrentProcessId())
{
	WakeEvent = FPlatformProcess::GetSynchEventFromPool(false);
	Thread = FRunnableThread::Create(this, TEXT("ReprologWriter"), 0, TPri_BelowNormal);
}

FReprologWriter::~FReprologWriter()
{
	if (Thread)
	{
		Thread->Kill(true);
		delete Thread;
	}
	FPlatformProcess::ReturnSynchEventToPool(WakeEvent);
}

void FReprologWriter::AddEvent(EReprologEventKind Kind, TFunctionRef<void(FReprologJsonWriter&)> WriteFields)
{
	if (!IsListening())
	{
		return;
	}

	FPendingEvent Event;
	Event.Cycles = FPlatformTime::Cycles64();
	Event.Kind = Kind;
	const TSharedRef<FReprologJsonWriter> Json = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Event.Json);
	Json->WriteObjectStart();
	WriteFields(*Json);
	Json->WriteObjectEnd();
	Json->Close();

	FScopeLock Lock(&PendingLock);
	Pending.Add(MoveTemp(Event));
}

uint32 FReprologWriter::Run()
{
	while (true)
	{
		// Read before the work, so that events queued before Stop are written by the last pass.
		const bool bLastPass = bStopping.load();
		const uint64 Now = FPlatformTime::Cycles64();
		PollListening(Now);
		if (IsListening() && !bSessionWritten)
		{
			bSessionWritten = WriteSession();
		}
		WritePendingEvents(Now);
		if (Now >= NextCleanup)
		{
			NextCleanup = Now + SecondsToCycles(Config.SegmentSeconds);
			DeleteOldSegments();
		}
		if (bLastPass)
		{
			break;
		}
		WakeEvent->Wait(Config.FlushIntervalMs);
	}
	Segment.Reset();
	bListening = false;
	return 0;
}

void FReprologWriter::Stop()
{
	bStopping = true;
	WakeEvent->Trigger();
}

void FReprologWriter::PollListening(uint64 Now)
{
	if (Now >= NextPoll)
	{
		NextPoll = Now + SecondsToCycles(Config.ListeningPollSeconds);

		FString Text;
		const EReadResult Result = ReadSharedFile(Config.Directory / TEXT("listening.json"), Text);
		if (Result == EReadResult::Missing)
		{
			ListeningUpdatedCycles = 0;
		}
		else if (Result == EReadResult::Ok)
		{
			// A file caught halfway through a write does not parse. The last value stays until the next poll.
			TSharedPtr<FJsonObject> Object;
			int64 UpdatedCycles = 0;
			if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Object) && Object.IsValid() && Object->TryGetNumberField(TEXT("updated_qpc"), UpdatedCycles))
			{
				ListeningUpdatedCycles = UpdatedCycles;
			}
		}
	}

	// The counter restarts with the computer, so a value ahead of now was left by an earlier boot.
	// It is read again here because the app may have updated the file after Now was taken.
	const int64 Age = static_cast<int64>(FPlatformTime::Cycles64()) - ListeningUpdatedCycles;
	const bool bNowListening = ListeningUpdatedCycles > 0 && Age >= 0 && Age <= static_cast<int64>(SecondsToCycles(Config.ListeningTimeoutSeconds));
	if (bNowListening != IsListening())
	{
		bSessionWritten = false;
		bListening = bNowListening;
		UE_LOG(LogReprolog, Log, TEXT("%s"), bNowListening ? TEXT("Reprolog app found. Writing events.") : TEXT("Reprolog app not found. Event writing stopped."));
	}
}

bool FReprologWriter::WriteSession()
{
	const FString Path = Config.Directory / FString::Printf(TEXT("session-%u.json"), ProcessId);
	const FString TempPath = Path + TEXT(".tmp");
	// IFileManager::Move deletes the destination first. This call replaces it in one step.
	return FFileHelper::SaveStringToFile(SessionJson, *TempPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		&& ::MoveFileExW(*TempPath, *Path, MOVEFILE_REPLACE_EXISTING) != 0;
}

void FReprologWriter::WritePendingEvents(uint64 Now)
{
	TArray<FPendingEvent> Events;
	{
		FScopeLock Lock(&PendingLock);
		Swap(Events, Pending);
	}

	if (Segment && (!IsListening() || Now - SegmentStart >= SecondsToCycles(Config.SegmentSeconds)))
	{
		Segment.Reset();
	}
	if (Events.IsEmpty() || !IsListening())
	{
		return;
	}

	if (!Segment)
	{
		const FString Path = Config.Directory / FString::Printf(TEXT("seg-%u-%d.jsonl"), ProcessId, NextSegmentIndex);
		Segment.Reset(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Path, false, true));
		if (!Segment)
		{
			UE_LOG(LogReprolog, Warning, TEXT("Could not open %s. %d events were not written."), *Path, Events.Num());
			return;
		}
		++NextSegmentIndex;
		SegmentStart = Now;
	}

	FString Lines;
	for (const FPendingEvent& Event : Events)
	{
		// Event.Json is an object. Its opening brace is replaced by the common fields.
		Lines += FString::Printf(TEXT("{\"q\":%llu,\"seq\":%llu,\"kind\":\"%s\""), Event.Cycles, NextSequence++, KindToString(Event.Kind));
		if (Event.Json.Len() > 2)
		{
			Lines += TEXT(",");
		}
		Lines += Event.Json.RightChop(1);
		Lines += TEXT("\n");
	}
	const FTCHARToUTF8 Utf8(*Lines, Lines.Len());
	if (!Segment->Write(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length()))
	{
		UE_LOG(LogReprolog, Warning, TEXT("Could not write %d events."), Events.Num());
		Segment.Reset();
	}
}

void FReprologWriter::DeleteOldSegments()
{
	// Includes segments left by earlier processes.
	TArray<FString> OldFiles;
	const FDateTime Oldest = FDateTime::UtcNow() - FTimespan::FromSeconds(Config.KeepSeconds);
	IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
	PlatformFile.IterateDirectoryStat(*Config.Directory, [&OldFiles, Oldest](const TCHAR* Path, const FFileStatData& Stat)
	{
		if (!Stat.bIsDirectory && Stat.ModificationTime < Oldest && FPaths::GetCleanFilename(Path).MatchesWildcard(TEXT("seg-*.jsonl")))
		{
			OldFiles.Add(Path);
		}
		return true;
	});
	for (const FString& Path : OldFiles)
	{
		// Fails while the app has the file open. The next pass tries again.
		PlatformFile.DeleteFile(*Path);
	}
}
