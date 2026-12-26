// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologWriter.h"

#include "Containers/StringConv.h"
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
	constexpr int32 WriteBufferBytes = 64 * 1024;
	// The app drops longer lines. The common fields and the line end take less than MaxCommonBytes.
	constexpr int32 MaxLineBytes = 4 * 1024;
	constexpr int32 MaxCommonBytes = 128;
	constexpr int32 MaxEventBytes = MaxLineBytes - MaxCommonBytes;
	// Lengths, in UTF-16 units, that text is cut to, tried in turn until the event fits.
	constexpr int32 CutTextLengths[] = { 1024, 256, 64 };
	constexpr double CrashLockWaitSeconds = 0.25;

	// Set by AddEvent while it builds an event again with shorter text.
	thread_local int32 GTextLimit = MAX_int32;
	thread_local bool GTextCut = false;

	// Waits a limited time: the owner may be the thread that crashed.
	bool TryLockFor(FCriticalSection& Lock, double Seconds)
	{
		const double End = FPlatformTime::Seconds() + Seconds;
		while (!Lock.TryLock())
		{
			if (FPlatformTime::Seconds() >= End)
			{
				return false;
			}
			FPlatformProcess::SleepNoStats(0.001f);
		}
		return true;
	}

	uint64 SecondsToCycles(double Seconds)
	{
		return static_cast<uint64>(Seconds / FPlatformTime::GetSecondsPerCycle64());
	}

	const ANSICHAR* KindToString(EReprologEventKind Kind)
	{
		switch (Kind)
		{
		case EReprologEventKind::Input: return "input";
		case EReprologEventKind::Sample: return "sample";
		default: return "engine";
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
	, SegmentPrefix(InConfig.Directory / FString::Printf(TEXT("seg-%u-"), FPlatformProcess::GetCurrentProcessId()))
	, ProcessId(FPlatformProcess::GetCurrentProcessId())
	, SessionJson(InSessionJson)
{
	Buffer.SetNumUninitialized(WriteBufferBytes);
	WakeEvent = FPlatformProcess::GetSynchEventFromPool(false);
	// Normal priority: a lower one can wait for seconds while the engine compiles shaders. The thread sleeps most of the time.
	Thread = FRunnableThread::Create(this, TEXT("ReprologWriter"), 0, TPri_Normal);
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

void FReprologWriter::SetSession(const FString& InSessionJson)
{
	FScopeLock Lock(&PendingLock);
	if (SessionJson != InSessionJson)
	{
		SessionJson = InSessionJson;
		bSessionWritten = false;
	}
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
	auto Build = [&Event, &WriteFields]
	{
		Event.Json.Reset();
		GTextCut = false;
		const TSharedRef<FReprologJsonWriter> Json = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Event.Json);
		Json->WriteObjectStart();
		WriteFields(*Json);
		if (GTextCut)
		{
			Json->WriteValue(TEXT("truncated"), true);
		}
		Json->WriteObjectEnd();
		Json->Close();
	};
	// UTF-8 needs at most three bytes for each UTF-16 unit, so most events need no count.
	auto Fits = [&Event]
	{
		return Event.Json.Len() * 3 <= MaxEventBytes || FTCHARToUTF8(*Event.Json, Event.Json.Len()).Length() <= MaxEventBytes;
	};

	Build();
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(CutTextLengths) && !Fits(); ++Index)
	{
		GTextLimit = CutTextLengths[Index];
		Build();
	}
	GTextLimit = MAX_int32;
	if (!Fits())
	{
		UE_LOG(LogReprolog, Warning, TEXT("An event of %d characters is too long and was not written."), Event.Json.Len());
		return;
	}

	FScopeLock Lock(&PendingLock);
	Pending.Add(MoveTemp(Event));
}

void FReprologWriter::WriteText(FReprologJsonWriter& Json, const TCHAR* Name, const FString& Value)
{
	if (Value.Len() <= GTextLimit)
	{
		Json.WriteValue(Name, Value);
		return;
	}
	int32 Length = GTextLimit;
	// Does not keep half of a character that takes two UTF-16 units.
	if ((Value[Length - 1] & 0xFC00) == 0xD800)
	{
		--Length;
	}
	Json.WriteValue(Name, Value.Left(Length));
	GTextCut = true;
}

uint32 FReprologWriter::Run()
{
	while (true)
	{
		// Read before the work, so that events queued before Stop are written by the last pass.
		const bool bLastPass = bStopping.load();
		FScopeLock Lock(&FileLock);
		if (bCrashed.load())
		{
			return 0;
		}
		const uint64 Now = FPlatformTime::Cycles64();
		PollListening(Now);
		if (IsListening() && !bSessionWritten)
		{
			// Set first: SetSession may clear it again during the write.
			bSessionWritten = true;
			if (!WriteSession())
			{
				bSessionWritten = false;
			}
		}
		WritePendingEvents(Now);
		if (Now >= NextCleanup)
		{
			NextCleanup = Now + SecondsToCycles(Config.SegmentSeconds);
			DeleteOldSegments();
		}
		if (bLastPass)
		{
			CloseSegment();
			bListening = false;
			return 0;
		}
		Lock.Unlock();
		WakeEvent->Wait(Config.FlushIntervalMs);
	}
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
	FString Content;
	{
		FScopeLock Lock(&PendingLock);
		Content = SessionJson;
	}
	const FString Path = Config.Directory / FString::Printf(TEXT("session-%u.json"), ProcessId);
	const FString TempPath = Path + TEXT(".tmp");
	// IFileManager::Move deletes the destination first. This call replaces it in one step.
	return FFileHelper::SaveStringToFile(Content, *TempPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		&& ::MoveFileExW(*TempPath, *Path, MOVEFILE_REPLACE_EXISTING) != 0;
}

void FReprologWriter::FlushOnCrash()
{
	if (bCrashed.exchange(true))
	{
		return;
	}
	if (TryLockFor(FileLock, CrashLockWaitSeconds))
	{
		if (IsListening() && TryLockFor(PendingLock, CrashLockWaitSeconds))
		{
			if (!Pending.IsEmpty() && (Segment || OpenSegment(FPlatformTime::Cycles64())))
			{
				WriteEvents(Pending);
			}
			// The events stay in the array, because emptying it would use the allocator.
			PendingLock.Unlock();
		}
		CloseSegment();
		FileLock.Unlock();
	}
	bListening = false;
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
		CloseSegment();
	}
	if (Events.IsEmpty() || !IsListening())
	{
		return;
	}

	if ((!Segment && !OpenSegment(Now)) || !WriteEvents(Events))
	{
		UE_LOG(LogReprolog, Warning, TEXT("Could not write %d events to %s%d.jsonl."), Events.Num(), *SegmentPrefix, NextSegmentIndex);
		CloseSegment();
	}
}

// The functions below also run while the process is crashing and must not use the engine allocator.

bool FReprologWriter::OpenSegment(uint64 Now)
{
	TCHAR Path[1024];
	if (FCString::Snprintf(Path, UE_ARRAY_COUNT(Path), TEXT("%s%d.jsonl"), *SegmentPrefix, NextSegmentIndex) <= 0)
	{
		return false;
	}
	const HANDLE File = ::CreateFileW(Path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (File == INVALID_HANDLE_VALUE)
	{
		return false;
	}
	Segment = File;
	SegmentStart = Now;
	++NextSegmentIndex;
	return true;
}

void FReprologWriter::CloseSegment()
{
	if (Segment)
	{
		::CloseHandle(Segment);
		Segment = nullptr;
	}
}

bool FReprologWriter::WriteEvents(const TArray<FPendingEvent>& Events)
{
	BufferUsed = 0;
	for (const FPendingEvent& Event : Events)
	{
		// Room for the event and for the common fields.
		if (WriteBufferBytes - BufferUsed < MaxEventBytes + 128 && !WriteBuffer())
		{
			return false;
		}
		// Event.Json is an object. Its opening brace is replaced by the common fields.
		const bool bHasFields = Event.Json.Len() > 2;
		BufferUsed += FCStringAnsi::Snprintf(Buffer.GetData() + BufferUsed, 128, "{\"q\":%llu,\"seq\":%llu,\"kind\":\"%s\"%s", Event.Cycles, NextSequence++, KindToString(Event.Kind), bHasFields ? "," : "");
		BufferUsed += ::WideCharToMultiByte(CP_UTF8, 0, *Event.Json + 1, Event.Json.Len() - 1, Buffer.GetData() + BufferUsed, WriteBufferBytes - BufferUsed, nullptr, nullptr);
		Buffer[BufferUsed++] = '\n';
	}
	return WriteBuffer();
}

bool FReprologWriter::WriteBuffer()
{
	::DWORD BytesWritten = 0;
	const bool bWritten = BufferUsed == 0 || (::WriteFile(Segment, Buffer.GetData(), BufferUsed, &BytesWritten, nullptr) != 0 && BytesWritten == static_cast<::DWORD>(BufferUsed));
	BufferUsed = 0;
	return bWritten;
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
