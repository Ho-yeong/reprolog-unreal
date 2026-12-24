// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/DefaultPawn.h"

#include "ReprologRestoreTestPawn.generated.h"

/** For the automation tests only. Receives ReprologRestore like a game would. */
UCLASS(Transient, NotPlaceable, HideDropdown)
class AReprologRestoreTestPawn : public ADefaultPawn
{
	GENERATED_BODY()

public:
	UFUNCTION()
	void ReprologRestore(const TMap<FString, FString>& Values, const FString& Contexts, const FString& BookmarkId, int32 Unknown)
	{
		ReceivedValues = Values;
		ReceivedContexts = Contexts;
		ReceivedId = BookmarkId;
		++Calls;
	}

	TMap<FString, FString> ReceivedValues;
	FString ReceivedContexts;
	FString ReceivedId;
	int32 Calls = 0;
};
