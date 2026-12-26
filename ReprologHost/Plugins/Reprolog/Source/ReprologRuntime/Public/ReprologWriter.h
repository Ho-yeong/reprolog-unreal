// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonWriter.h"

#include <atomic>

class FEvent;
class FRunnableThread;

using FReprologJsonWriter = TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>;

enum class EReprologEventKind : uint8
{
	Input,
	Engine,
	Sample
};

struct FReprologWriterConfig
{
	/** Directory shared with the Reprolog app. */
	FString Directory;

	double ListeningTimeoutSeconds = 15.0;
	double ListeningPollSeconds = 1.0;
	double SegmentSeconds = 5.0;
	double KeepSeconds = 180.0;
	uint32 FlushIntervalMs = 250;
};

/**
 * Writes session-<pid>.json and seg-<pid>-<n>.jsonl from a background thread.
 * Nothing is written unless listening.json in the same directory was updated recently by the app.
 */
class REPROLOGRUNTIME_API FReprologWriter final : public FRunnable
{
public:
	FReprologWriter(const FReprologWriterConfig& InConfig, const FString& InSessionJson);
	virtual ~FReprologWriter() override;

	/** The writer of this process. Null in commandlets and after shutdown. Game thread only. */
	static FReprologWriter* Get();

	/** True while the app is listening. */
	bool IsListening() const { return bListening.load(std::memory_order_relaxed); }

	/** Replaces the content of the session file. Callable from any thread. */
	void SetSession(const FString& InSessionJson);

	/**
	 * Queues one event line. Callable from any thread. WriteFields adds the fields that follow q, seq and kind,
	 * and is not called when the app is not listening.
	 */
	void AddEvent(EReprologEventKind Kind, TFunctionRef<void(FReprologJsonWriter&)> WriteFields);

	/**
	 * Writes a text field that the game sets, inside WriteFields. When the line would be longer than the app reads (4 KiB),
	 * AddEvent calls WriteFields again with this text cut shorter, and adds "truncated": true.
	 */
	static void WriteText(FReprologJsonWriter& Json, const TCHAR* Name, const FString& Value);

	/**
	 * Writes the queued events on the calling thread and ends writing for good. Called while the process is crashing:
	 * does not use the engine allocator, and gives up after a short wait when another thread holds a lock.
	 */
	void FlushOnCrash();

	virtual uint32 Run() override;
	virtual void Stop() override;

private:
	struct FPendingEvent
	{
		uint64 Cycles;
		EReprologEventKind Kind;
		FString Json;
	};

	void PollListening(uint64 Now);
	bool WriteSession();
	void WritePendingEvents(uint64 Now);
	bool OpenSegment(uint64 Now);
	void CloseSegment();
	bool WriteEvents(const TArray<FPendingEvent>& Events);
	bool WriteBuffer();
	void DeleteOldSegments();

	const FReprologWriterConfig Config;
	const FString SegmentPrefix;
	const uint32 ProcessId;

	FCriticalSection PendingLock;
	TArray<FPendingEvent> Pending;
	FString SessionJson;

	std::atomic<bool> bListening{ false };
	std::atomic<bool> bSessionWritten{ false };
	std::atomic<bool> bStopping{ false };
	std::atomic<bool> bCrashed{ false };
	FEvent* WakeEvent = nullptr;
	FRunnableThread* Thread = nullptr;

	// Guards the members below. Held by the writer thread during a pass, and by FlushOnCrash.
	FCriticalSection FileLock;
	void* Segment = nullptr;
	TArray<ANSICHAR> Buffer;
	int32 BufferUsed = 0;
	uint64 SegmentStart = 0;
	uint64 NextPoll = 0;
	uint64 NextCleanup = 0;
	int64 ListeningUpdatedCycles = 0;
	uint64 NextSequence = 0;
	int32 NextSegmentIndex = 0;
};
