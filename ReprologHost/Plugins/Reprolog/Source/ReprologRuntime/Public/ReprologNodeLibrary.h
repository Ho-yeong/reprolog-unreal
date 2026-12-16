// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "ReprologNodeLibrary.generated.h"

class FReprologWriter;

/**
 * Functions behind the Reprolog Event and Reprolog Context nodes. Hidden in the Blueprint menu: a Blueprint that calls
 * them directly would crash in Shipping builds, where this module does not exist. The nodes handle that case.
 */
UCLASS()
class REPROLOGRUNTIME_API UReprologNodeLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Writes one event. */
	UFUNCTION(BlueprintCallable, Category = "Reprolog", meta = (BlueprintInternalUseOnly = "true"))
	static void RecordEvent(const FString& Name, const FString& Value);

	/** Stores a value that stays valid until it is set again. Writes a line when the value changes. */
	UFUNCTION(BlueprintCallable, Category = "Reprolog", meta = (BlueprintInternalUseOnly = "true"))
	static void SetContext(const FString& Key, const FString& Value);

	/** Writes every stored context value, for an app that started after they were set. */
	static void WriteCurrentContexts(FReprologWriter& Writer);

	/**
	 * Text and its replacement for characters that would split or end a console command. Apply in order to encode and
	 * in reverse order to decode.
	 */
	static TConstArrayView<TPair<const TCHAR*, const TCHAR*>> GetCommandEscapes();

	/** The stored context values. */
	static const TMap<FString, FString>& GetContexts();

	/** Forgets all context values. */
	static void ClearContexts();
};
