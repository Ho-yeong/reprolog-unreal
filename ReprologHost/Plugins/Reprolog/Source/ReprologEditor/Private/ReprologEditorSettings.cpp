// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologEditorSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ReprologEditorSettings)

FName UReprologEditorSettings::GetContainerName() const
{
	return TEXT("Editor");
}

void UReprologEditorSettings::TurnOffKeyNames()
{
	UReprologEditorSettings* Settings = GetMutableDefault<UReprologEditorSettings>();
	Settings->bRecordKeyNames = false;
	Settings->SaveConfig();
}

FName UReprologEditorSettings::GetCategoryName() const
{
	return TEXT("Plugins");
}
