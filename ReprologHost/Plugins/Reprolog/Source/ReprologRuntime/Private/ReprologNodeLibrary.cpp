// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologNodeLibrary.h"

#include "CoreGlobals.h"
#include "HAL/IConsoleManager.h"
#include "ReprologLog.h"
#include "ReprologWriter.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ReprologNodeLibrary)

namespace
{
	TMap<FString, FString> GReprologContexts;

	void WriteNodeLine(FReprologWriter& Writer, const TCHAR* Type, const TCHAR* NameField, const FString& Name, const FString& Value)
	{
		Writer.AddEvent(EReprologEventKind::Engine, [&](FReprologJsonWriter& Json)
		{
			Json.WriteValue(TEXT("type"), Type);
			FReprologWriter::WriteText(Json, NameField, Name);
			FReprologWriter::WriteText(Json, TEXT("value"), Value);
#if WITH_EDITOR
			if (UE::GetPlayInEditorID() != INDEX_NONE)
			{
				Json.WriteValue(TEXT("pie_instance"), UE::GetPlayInEditorID());
			}
#endif
			Json.WriteValue(TEXT("frame"), static_cast<int64>(GFrameCounter));
		});
	}

	// Packaged Development builds reach the functions through these commands when the nodes are kept in cooked builds.
	// The nodes put "=" before each argument, so that an empty one is still an argument, and encode special characters.
	FString DecodeArgument(const TArray<FString>& Args, int32 Index)
	{
		if (!Args.IsValidIndex(Index))
		{
			return FString();
		}
		FString Text = Args[Index];
		Text.RemoveFromStart(TEXT("="));
		const TConstArrayView<TPair<const TCHAR*, const TCHAR*>> Escapes = UReprologNodeLibrary::GetCommandEscapes();
		for (int32 Escape = Escapes.Num() - 1; Escape >= 0; --Escape)
		{
			Text.ReplaceInline(Escapes[Escape].Value, Escapes[Escape].Key, ESearchCase::CaseSensitive);
		}
		return Text;
	}

	FAutoConsoleCommand GReprologEventCommand(
		TEXT("Reprolog.Event"), TEXT("Writes a Reprolog event. Arguments: name, value."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			UReprologNodeLibrary::RecordEvent(DecodeArgument(Args, 0), DecodeArgument(Args, 1));
		}));

	FAutoConsoleCommand GReprologContextCommand(
		TEXT("Reprolog.Context"), TEXT("Sets a Reprolog context value. Arguments: key, value."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			UReprologNodeLibrary::SetContext(DecodeArgument(Args, 0), DecodeArgument(Args, 1));
		}));
}

void UReprologNodeLibrary::RecordEvent(const FString& Name, const FString& Value)
{
	UE_LOG(LogReprolog, Log, TEXT("Event: %s = %s"), *Name, *Value);
	if (FReprologWriter* Writer = FReprologWriter::Get())
	{
		WriteNodeLine(*Writer, TEXT("event"), TEXT("name"), Name, Value);
	}
}

void UReprologNodeLibrary::SetContext(const FString& Key, const FString& Value)
{
	const FString* Current = GReprologContexts.Find(Key);
	if (Current && Current->Equals(Value, ESearchCase::CaseSensitive))
	{
		return;
	}
	GReprologContexts.Add(Key, Value);
	UE_LOG(LogReprolog, Log, TEXT("Context: %s = %s"), *Key, *Value);
	if (FReprologWriter* Writer = FReprologWriter::Get())
	{
		WriteNodeLine(*Writer, TEXT("context"), TEXT("key"), Key, Value);
	}
}

void UReprologNodeLibrary::WriteCurrentContexts(FReprologWriter& Writer)
{
	for (const TPair<FString, FString>& Context : GReprologContexts)
	{
		WriteNodeLine(Writer, TEXT("context_current"), TEXT("key"), Context.Key, Context.Value);
	}
}

const TMap<FString, FString>& UReprologNodeLibrary::GetContexts()
{
	return GReprologContexts;
}

void UReprologNodeLibrary::ClearContexts()
{
	GReprologContexts.Reset();
}

TConstArrayView<TPair<const TCHAR*, const TCHAR*>> UReprologNodeLibrary::GetCommandEscapes()
{
	// "%" comes first because the others add it. "/" is here because "//" starts a comment.
	static const TPair<const TCHAR*, const TCHAR*> Escapes[] = {
		{ TEXT("%"), TEXT("%25") }, { TEXT(" "), TEXT("%20") }, { TEXT("\t"), TEXT("%09") }, { TEXT("\n"), TEXT("%0A") }, { TEXT("\r"), TEXT("%0D") },
		{ TEXT("\""), TEXT("%22") }, { TEXT("|"), TEXT("%7C") }, { TEXT("/"), TEXT("%2F") }
	};
	return Escapes;
}
