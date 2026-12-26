// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologWriter.h"

#include "Containers/StringConv.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	void WriteListening(const FString& Directory, double AgeSeconds)
	{
		const int64 Updated = static_cast<int64>(FPlatformTime::Cycles64()) - static_cast<int64>(AgeSeconds / FPlatformTime::GetSecondsPerCycle64());
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"app_pid\":1,\"updated_qpc\":%lld}"), Updated), *(Directory / TEXT("listening.json")));
	}

	bool WaitForListening(const FReprologWriter& Writer, bool bExpected)
	{
		const double End = FPlatformTime::Seconds() + 5.0;
		while (Writer.IsListening() != bExpected && FPlatformTime::Seconds() < End)
		{
			FPlatformProcess::Sleep(0.01f);
		}
		return Writer.IsListening() == bExpected;
	}

	void AddNumber(FReprologWriter& Writer, int32 Number)
	{
		Writer.AddEvent(EReprologEventKind::Engine, [Number](FReprologJsonWriter& Json)
		{
			Json.WriteValue(TEXT("name"), TEXT("quote \" and é"));
			Json.WriteValue(TEXT("number"), Number);
		});
	}

	TArray<FString> FindFiles(const FString& Directory, const TCHAR* Pattern)
	{
		TArray<FString> Names;
		IFileManager::Get().FindFiles(Names, *(Directory / Pattern), true, false);
		return Names;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologWriterTest, "Reprolog.Writer", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologWriterTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("ReprologWriterTest"));
	IFileManager& Files = IFileManager::Get();
	Files.DeleteDirectory(*Directory, false, true);
	Files.MakeDirectory(*Directory, true);

	const FString OldSegment = Directory / TEXT("seg-1-0.jsonl");
	const FString RecentSegment = Directory / TEXT("seg-1-1.jsonl");
	const FString OtherFile = Directory / TEXT("notes.jsonl");
	for (const FString& Path : { OldSegment, RecentSegment, OtherFile })
	{
		FFileHelper::SaveStringToFile(TEXT("{}\n"), *Path);
	}
	Files.SetTimeStamp(*OldSegment, FDateTime::UtcNow() - FTimespan::FromSeconds(200.0));
	Files.SetTimeStamp(*OtherFile, FDateTime::UtcNow() - FTimespan::FromSeconds(200.0));

	FReprologWriterConfig Config;
	Config.Directory = Directory;
	Config.ListeningTimeoutSeconds = 2.0;
	Config.ListeningPollSeconds = 0.05;
	Config.SegmentSeconds = 0.5;
	Config.FlushIntervalMs = 20;
	const FString SessionName = FString::Printf(TEXT("session-%u.json"), FPlatformProcess::GetCurrentProcessId());
	const FString SegmentPattern = FString::Printf(TEXT("seg-%u-*.jsonl"), FPlatformProcess::GetCurrentProcessId());

	{
		FReprologWriter Writer(Config, TEXT("{\"format_v\":1}"));

		// No file, an out of date file, and a file from an earlier boot.
		for (int32 Case = 0; Case < 3; ++Case)
		{
			if (Case > 0)
			{
				WriteListening(Directory, Case == 1 ? 60.0 : -60.0);
			}
			FPlatformProcess::Sleep(0.3f);
			AddNumber(Writer, -1);
			TestFalse(FString::Printf(TEXT("Not listening, case %d"), Case), Writer.IsListening());
		}
		FPlatformProcess::Sleep(0.1f);
		TestFalse(TEXT("No session file before the app listens"), Files.FileExists(*(Directory / SessionName)));
		TestEqual(TEXT("No segments before the app listens"), FindFiles(Directory, *SegmentPattern).Num(), 0);
		TestFalse(TEXT("Old segment is deleted"), Files.FileExists(*OldSegment));
		TestTrue(TEXT("Recent segment is kept"), Files.FileExists(*RecentSegment));
		TestTrue(TEXT("Other files are kept"), Files.FileExists(*OtherFile));

		WriteListening(Directory, 0.0);
		TestTrue(TEXT("Listening starts"), WaitForListening(Writer, true));
		for (int32 Number = 0; Number < 10; ++Number)
		{
			AddNumber(Writer, Number);
			FPlatformProcess::Sleep(0.1f);
		}

		// The file is not updated any more.
		TestTrue(TEXT("Listening stops"), WaitForListening(Writer, false));
		AddNumber(Writer, -1);

		WriteListening(Directory, 0.0);
		TestTrue(TEXT("Listening starts again"), WaitForListening(Writer, true));
		AddNumber(Writer, 10);
		// Destroyed right away: the last event must still be written.
	}

	FString Session;
	FFileHelper::LoadFileToString(Session, *(Directory / SessionName));
	TestEqual(TEXT("Session content"), Session, FString(TEXT("{\"format_v\":1}")));
	TestEqual(TEXT("No temporary file is left"), FindFiles(Directory, TEXT("*.tmp")).Num(), 0);

	const int32 SegmentCount = FindFiles(Directory, *SegmentPattern).Num();
	TestTrue(TEXT("Events are split into several segments"), SegmentCount >= 3);
	int32 Expected = 0;
	int64 LastCycles = 0;
	for (int32 Index = 0; Index < SegmentCount; ++Index)
	{
		TArray<FString> Lines;
		const FString Path = Directory / FString::Printf(TEXT("seg-%u-%d.jsonl"), FPlatformProcess::GetCurrentProcessId(), Index);
		TestTrue(TEXT("Segment numbers have no gaps"), FFileHelper::LoadFileToStringArray(Lines, *Path));
		for (const FString& Line : Lines)
		{
			if (Line.IsEmpty())
			{
				continue;
			}
			TSharedPtr<FJsonObject> Object;
			if (!TestTrue(TEXT("Line parses"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line), Object) && Object.IsValid()))
			{
				continue;
			}
			const int64 Cycles = static_cast<int64>(Object->GetNumberField(TEXT("q")));
			TestTrue(TEXT("q increases"), Cycles > LastCycles);
			LastCycles = Cycles;
			TestEqual(TEXT("seq"), static_cast<int32>(Object->GetNumberField(TEXT("seq"))), Expected);
			TestEqual(TEXT("number"), static_cast<int32>(Object->GetNumberField(TEXT("number"))), Expected);
			TestEqual(TEXT("kind"), Object->GetStringField(TEXT("kind")), FString(TEXT("engine")));
			TestEqual(TEXT("Text survives"), Object->GetStringField(TEXT("name")), FString(TEXT("quote \" and é")));
			++Expected;
		}
	}
	TestEqual(TEXT("All events are written"), Expected, 11);

	Files.DeleteDirectory(*Directory, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologWriterCrashTest, "Reprolog.WriterCrashFlush", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologWriterCrashTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("ReprologWriterCrashTest"));
	IFileManager& Files = IFileManager::Get();
	Files.DeleteDirectory(*Directory, false, true);
	Files.MakeDirectory(*Directory, true);
	WriteListening(Directory, 0.0);

	// The thread does not wake up again during the test, so only FlushOnCrash can write the events.
	FReprologWriterConfig Config;
	Config.Directory = Directory;
	Config.FlushIntervalMs = 60000;
	FReprologWriter Writer(Config, TEXT("{}"));
	TestTrue(TEXT("Listening starts"), WaitForListening(Writer, true));
	FPlatformProcess::Sleep(0.2f);

	// More than one write buffer.
	constexpr int32 EventCount = 3000;
	for (int32 Number = 0; Number < EventCount; ++Number)
	{
		AddNumber(Writer, Number);
	}
	AddExpectedMessagePlain(TEXT("is too long and was not written"), ELogVerbosity::Warning, EAutomationExpectedErrorFlags::Contains, 1);
	Writer.AddEvent(EReprologEventKind::Engine, [](FReprologJsonWriter& Json) { Json.WriteValue(TEXT("name"), FString::ChrN(20000, TEXT('x'))); });

	const FString SegmentPattern = FString::Printf(TEXT("seg-%u-*.jsonl"), FPlatformProcess::GetCurrentProcessId());
	TestEqual(TEXT("Nothing is written before the crash"), FindFiles(Directory, *SegmentPattern).Num(), 0);
	Writer.FlushOnCrash();
	Writer.FlushOnCrash();
	TestFalse(TEXT("Writing has ended"), Writer.IsListening());

	const TArray<FString> Segments = FindFiles(Directory, *SegmentPattern);
	if (TestEqual(TEXT("One segment"), Segments.Num(), 1))
	{
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *(Directory / Segments[0]));
		Lines.Remove(FString());
		TestEqual(TEXT("All events are written"), Lines.Num(), EventCount);
		int32 Matching = 0;
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			TSharedPtr<FJsonObject> Object;
			if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Lines[Index]), Object) && Object.IsValid()
				&& static_cast<int32>(Object->GetNumberField(TEXT("number"))) == Index && static_cast<int32>(Object->GetNumberField(TEXT("seq"))) == Index)
			{
				++Matching;
			}
		}
		TestEqual(TEXT("Lines parse and are in order"), Matching, EventCount);
	}

	Files.DeleteDirectory(*Directory, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologWriterLineLimitTest, "Reprolog.WriterLineLimit", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologWriterLineLimitTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("ReprologWriterLineLimitTest"));
	IFileManager& Files = IFileManager::Get();
	Files.DeleteDirectory(*Directory, false, true);
	Files.MakeDirectory(*Directory, true);
	WriteListening(Directory, 0.0);

	// Two bytes each in UTF-8.
	const FString LongText = FString::ChrN(3000, TEXT('\x00E9'));
	// Four bytes for each pair. The pair at the cut is kept whole or dropped.
	FString Pairs = TEXT("a");
	for (int32 Index = 0; Index < 2000; ++Index)
	{
		Pairs.AppendChar(TEXT('\xD83D'));
		Pairs.AppendChar(TEXT('\xDE00'));
	}

	{
		FReprologWriterConfig Config;
		Config.Directory = Directory;
		Config.ListeningPollSeconds = 0.05;
		Config.FlushIntervalMs = 20;
		FReprologWriter Writer(Config, TEXT("{}"));
		TestTrue(TEXT("Listening starts"), WaitForListening(Writer, true));

		Writer.AddEvent(EReprologEventKind::Engine, [&](FReprologJsonWriter& Json) { FReprologWriter::WriteText(Json, TEXT("value"), LongText); });
		Writer.AddEvent(EReprologEventKind::Engine, [&](FReprologJsonWriter& Json)
		{
			FReprologWriter::WriteText(Json, TEXT("name"), Pairs);
			FReprologWriter::WriteText(Json, TEXT("value"), Pairs);
		});
		Writer.AddEvent(EReprologEventKind::Engine, [](FReprologJsonWriter& Json) { FReprologWriter::WriteText(Json, TEXT("value"), TEXT("short")); });
		// Text not written with WriteText is not cut.
		AddExpectedMessagePlain(TEXT("is too long and was not written"), ELogVerbosity::Warning, EAutomationExpectedErrorFlags::Contains, 1);
		Writer.AddEvent(EReprologEventKind::Engine, [](FReprologJsonWriter& Json) { Json.WriteValue(TEXT("value"), FString::ChrN(5000, TEXT('x'))); });
	}

	const TArray<FString> Segments = FindFiles(Directory, *FString::Printf(TEXT("seg-%u-*.jsonl"), FPlatformProcess::GetCurrentProcessId()));
	if (TestEqual(TEXT("One segment"), Segments.Num(), 1))
	{
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *(Directory / Segments[0]));
		Lines.Remove(FString());
		if (TestEqual(TEXT("Lines"), Lines.Num(), 3))
		{
			TArray<TSharedPtr<FJsonObject>> Objects;
			for (const FString& Line : Lines)
			{
				// With the line end.
				TestTrue(TEXT("Line fits in 4 KiB"), FTCHARToUTF8(*Line, Line.Len()).Length() + 1 <= 4096);
				TSharedPtr<FJsonObject> Object;
				TestTrue(TEXT("Line parses"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line), Object) && Object.IsValid());
				Objects.Add(Object.IsValid() ? Object : MakeShared<FJsonObject>());
			}

			const FString Cut = Objects[0]->GetStringField(TEXT("value"));
			TestTrue(TEXT("Long text is cut"), Cut.Len() > 0 && Cut.Len() < LongText.Len() && LongText.StartsWith(Cut));
			TestTrue(TEXT("Cut line is marked"), Objects[0]->HasTypedField<EJson::Boolean>(TEXT("truncated")) && Objects[0]->GetBoolField(TEXT("truncated")));

			const FString CutPairs = Objects[1]->GetStringField(TEXT("value"));
			TestTrue(TEXT("Pairs are cut"), CutPairs.Len() > 1 && Pairs.StartsWith(CutPairs));
			TestTrue(TEXT("No half pair at the end"), (CutPairs[CutPairs.Len() - 1] & 0xFC00) == 0xDC00);
			TestEqual(TEXT("Both fields are cut alike"), Objects[1]->GetStringField(TEXT("name")), CutPairs);

			TestEqual(TEXT("Short text stays"), Objects[2]->GetStringField(TEXT("value")), FString(TEXT("short")));
			TestFalse(TEXT("Short line is not marked"), Objects[2]->HasField(TEXT("truncated")));
		}
	}

	Files.DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
