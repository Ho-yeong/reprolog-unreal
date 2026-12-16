// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologBookmark.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Policies/PrettyJsonPrintPolicy.h"
#include "ReprologWorldFields.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	using FBookmarkWriter = TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>;

	void WriteNumbers(FBookmarkWriter& Json, const TCHAR* Name, double X, double Y, double Z)
	{
		Json.WriteRawJSONValue(Name, FString::Printf(TEXT("[%s, %s, %s]"), *ReprologWorld::NumberToJson(X, 3), *ReprologWorld::NumberToJson(Y, 3), *ReprologWorld::NumberToJson(Z, 3)));
	}

	bool ReadNumbers(const FJsonObject& Object, const TCHAR* Name, double& X, double& Y, double& Z)
	{
		const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
		return Object.TryGetArrayField(Name, Array) && Array->Num() == 3 && (*Array)[0]->TryGetNumber(X) && (*Array)[1]->TryGetNumber(Y) && (*Array)[2]->TryGetNumber(Z);
	}
}

FString FReprologBookmark::GetDirectory()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Reprolog/Bookmarks"));
}

FString FReprologBookmark::GetBugItGo() const
{
	// The engine uses the pawn's location with the camera's rotation.
	const FVector& Location = PawnClass.IsEmpty() ? CameraLocation : PawnLocation;
	return FString::Printf(TEXT("BugItGo %f %f %f %f %f %f"), Location.X, Location.Y, Location.Z, CameraRotation.Pitch, CameraRotation.Yaw, CameraRotation.Roll);
}

bool FReprologBookmark::Save(const FString& Directory) const
{
	FString Text;
	const TSharedRef<FBookmarkWriter> Json = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Text);
	Json->WriteObjectStart();
	Json->WriteValue(TEXT("format_v"), 1);
	Json->WriteValue(TEXT("id"), Id);
	Json->WriteValue(TEXT("created"), CreatedUtc.ToIso8601());
	Json->WriteValue(TEXT("q"), static_cast<int64>(Cycles));
	Json->WriteValue(TEXT("note"), Note);
	Json->WriteValue(TEXT("map"), Map);
	Json->WriteRawJSONValue(TEXT("game_time"), ReprologWorld::NumberToJson(GameTime, 3));
	Json->WriteValue(TEXT("frame"), Frame);
	if (!PawnClass.IsEmpty())
	{
		Json->WriteValue(TEXT("pawn_class"), PawnClass);
		WriteNumbers(*Json, TEXT("pawn_pos"), PawnLocation.X, PawnLocation.Y, PawnLocation.Z);
		WriteNumbers(*Json, TEXT("pawn_rot"), PawnRotation.Pitch, PawnRotation.Yaw, PawnRotation.Roll);
	}
	WriteNumbers(*Json, TEXT("cam_pos"), CameraLocation.X, CameraLocation.Y, CameraLocation.Z);
	WriteNumbers(*Json, TEXT("cam_rot"), CameraRotation.Pitch, CameraRotation.Yaw, CameraRotation.Roll);
	Json->WriteRawJSONValue(TEXT("cam_fov"), ReprologWorld::NumberToJson(CameraFov, 2));
	Json->WriteValue(TEXT("bugitgo"), GetBugItGo());
	Json->WriteArrayStart(TEXT("values"));
	for (const FReprologBookmarkValue& Value : Values)
	{
		Json->WriteObjectStart();
		Json->WriteValue(TEXT("name"), Value.Name);
		Json->WriteValue(TEXT("value"), Value.Value);
		Json->WriteValue(TEXT("owner"), Value.Owner);
		Json->WriteObjectEnd();
	}
	Json->WriteArrayEnd();
	Json->WriteObjectStart(TEXT("contexts"));
	for (const TPair<FString, FString>& Context : Contexts)
	{
		Json->WriteValue(Context.Key, Context.Value);
	}
	Json->WriteObjectEnd();
	Json->WriteValue(TEXT("engine"), Engine);
	Json->WriteValue(TEXT("build"), Build);
	Json->WriteValue(TEXT("project_version"), ProjectVersion);
	Json->WriteValue(TEXT("screenshot"), Screenshot);
	Json->WriteObjectEnd();
	Json->Close();

	const FString File = Directory / Id + TEXT(".json");
	const FString Temporary = File + TEXT(".tmp");
	if (FFileHelper::SaveStringToFile(Text, *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && IFileManager::Get().Move(*File, *Temporary, true))
	{
		return true;
	}
	IFileManager::Get().Delete(*Temporary, false, false, true);
	return false;
}

bool FReprologBookmark::Load(const FString& File, FReprologBookmark& OutBookmark)
{
	FString Text;
	TSharedPtr<FJsonObject> Object;
	int32 FormatVersion = 0;
	FReprologBookmark Result;
	if (!FFileHelper::LoadFileToString(Text, *File, FFileHelper::EHashOptions::None, FILEREAD_Silent)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Object) || !Object
		|| !Object->TryGetNumberField(TEXT("format_v"), FormatVersion) || FormatVersion != 1
		|| !Object->TryGetStringField(TEXT("map"), Result.Map))
	{
		return false;
	}

	// The file name counts, so that a copied or renamed file is its own bookmark.
	Result.Id = FPaths::GetBaseFilename(File);
	FString Created;
	if (Object->TryGetStringField(TEXT("created"), Created))
	{
		FDateTime::ParseIso8601(*Created, Result.CreatedUtc);
	}
	int64 Ticks = 0;
	Object->TryGetNumberField(TEXT("q"), Ticks);
	Result.Cycles = static_cast<uint64>(Ticks);
	Object->TryGetStringField(TEXT("note"), Result.Note);
	Object->TryGetNumberField(TEXT("game_time"), Result.GameTime);
	Object->TryGetNumberField(TEXT("frame"), Result.Frame);
	Object->TryGetStringField(TEXT("pawn_class"), Result.PawnClass);
	ReadNumbers(*Object, TEXT("pawn_pos"), Result.PawnLocation.X, Result.PawnLocation.Y, Result.PawnLocation.Z);
	ReadNumbers(*Object, TEXT("pawn_rot"), Result.PawnRotation.Pitch, Result.PawnRotation.Yaw, Result.PawnRotation.Roll);
	ReadNumbers(*Object, TEXT("cam_pos"), Result.CameraLocation.X, Result.CameraLocation.Y, Result.CameraLocation.Z);
	ReadNumbers(*Object, TEXT("cam_rot"), Result.CameraRotation.Pitch, Result.CameraRotation.Yaw, Result.CameraRotation.Roll);
	Object->TryGetNumberField(TEXT("cam_fov"), Result.CameraFov);
	const TArray<TSharedPtr<FJsonValue>>* ValueArray = nullptr;
	if (Object->TryGetArrayField(TEXT("values"), ValueArray))
	{
		for (const TSharedPtr<FJsonValue>& Item : *ValueArray)
		{
			const TSharedPtr<FJsonObject>* Fields = nullptr;
			if (Item->TryGetObject(Fields))
			{
				FReprologBookmarkValue& Value = Result.Values.AddDefaulted_GetRef();
				(*Fields)->TryGetStringField(TEXT("name"), Value.Name);
				(*Fields)->TryGetStringField(TEXT("value"), Value.Value);
				(*Fields)->TryGetStringField(TEXT("owner"), Value.Owner);
			}
		}
	}
	const TSharedPtr<FJsonObject>* ContextObject = nullptr;
	if (Object->TryGetObjectField(TEXT("contexts"), ContextObject))
	{
		for (const auto& Pair : (*ContextObject)->Values)
		{
			FString Value;
			if (Pair.Value && Pair.Value->TryGetString(Value))
			{
				Result.Contexts.Add(FString(Pair.Key), Value);
			}
		}
	}
	Object->TryGetStringField(TEXT("engine"), Result.Engine);
	Object->TryGetStringField(TEXT("build"), Result.Build);
	Object->TryGetStringField(TEXT("project_version"), Result.ProjectVersion);
	Object->TryGetStringField(TEXT("screenshot"), Result.Screenshot);
	OutBookmark = MoveTemp(Result);
	return true;
}
