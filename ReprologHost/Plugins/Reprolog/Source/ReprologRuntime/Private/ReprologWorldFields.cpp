// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologWorldFields.h"

#include "Engine/World.h"
#include "UObject/Package.h"

namespace ReprologWorld
{
	static FString NumberToJson(double Value, int32 Decimals)
	{
		return FMath::IsFinite(Value) ? FString::Printf(TEXT("%.*f"), Decimals, Value) : FString(TEXT("null"));
	}

	bool IsRecorded(const UWorld* World)
	{
		return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
	}

	FString GetPackageName(const UObject& Object)
	{
		return UWorld::RemovePIEPrefix(Object.GetOutermost()->GetName());
	}

	void WriteFields(FReprologJsonWriter& Json, const UWorld& World)
	{
		Json.WriteValue(TEXT("map"), GetPackageName(World));
		if (World.WorldType == EWorldType::PIE)
		{
			Json.WriteValue(TEXT("pie_instance"), World.GetOutermost()->GetPIEInstanceID());
		}
	}

	void WriteNumber(FReprologJsonWriter& Json, const TCHAR* Name, double Value, int32 Decimals)
	{
		Json.WriteRawJSONValue(Name, NumberToJson(Value, Decimals));
	}

	void WriteVector(FReprologJsonWriter& Json, const TCHAR* Name, double X, double Y, double Z)
	{
		Json.WriteRawJSONValue(Name, FString::Printf(TEXT("[%s,%s,%s]"), *NumberToJson(X, 2), *NumberToJson(Y, 2), *NumberToJson(Z, 2)));
	}
}
