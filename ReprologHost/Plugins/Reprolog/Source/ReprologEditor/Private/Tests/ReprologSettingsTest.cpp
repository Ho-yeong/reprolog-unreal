// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologSettings.h"

#include "HAL/FileManager.h"
#include "ISettingsCategory.h"
#include "ISettingsContainer.h"
#include "ISettingsModule.h"
#include "InputAction.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReprologSettingsTest, "Reprolog.Settings", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReprologSettingsTest::RunTest(const FString& Parameters)
{
	// The panel is listed under Project Settings > Plugins. The engine registers sections when the window opens.
	const UReprologSettings* Defaults = GetDefault<UReprologSettings>();
	ISettingsModule& SettingsModule = FModuleManager::LoadModuleChecked<ISettingsModule>("Settings");
	SettingsModule.ShowViewer(Defaults->GetContainerName(), TEXT("Plugins"), Defaults->GetSectionName());
	const TSharedPtr<ISettingsContainer> Project = SettingsModule.GetContainer(Defaults->GetContainerName());
	const TSharedPtr<ISettingsCategory> Plugins = Project.IsValid() ? Project->GetCategory(TEXT("Plugins")) : nullptr;
	TestTrue(TEXT("Settings section is registered"), Plugins.IsValid() && Plugins->GetSection(Defaults->GetSectionName()).IsValid());

	// Saved values can be read back.
	const FString IniPath = FPaths::ConvertRelativePathToFull(FPaths::CreateTempFilename(*FPaths::ProjectIntermediateDir(), TEXT("ReprologSettings"), TEXT(".ini")));
	FFileHelper::SaveStringToFile(
		TEXT("[/Script/ReprologRuntime.ReprologSettings]\n")
		TEXT("RecordedInputActions=/Game/Input/IA_Jump.IA_Jump\n")
		TEXT("RecordedInputActions=/Game/Input/IA_Move.IA_Move\n")
		TEXT("BookmarkKey=F8\n")
		TEXT("bLogDamage=False\n")
		TEXT("HitchThresholdMs=55.0\n")
		TEXT("bKeepNodesInCookedBuilds=True\n"), *IniPath);
	UReprologSettings* Loaded = NewObject<UReprologSettings>();
	Loaded->LoadConfig(nullptr, *IniPath);
	GConfig->UnloadFile(IniPath);
	IFileManager::Get().Delete(*IniPath);

	if (TestEqual(TEXT("Recorded actions"), Loaded->RecordedInputActions.Num(), 2))
	{
		TestEqual(TEXT("Action path"), Loaded->RecordedInputActions[1].ToString(), FString(TEXT("/Game/Input/IA_Move.IA_Move")));
	}
	TestTrue(TEXT("Bookmark key"), Loaded->BookmarkKey == EKeys::F8);
	TestFalse(TEXT("Damage log"), Loaded->bLogDamage);
	TestTrue(TEXT("Unset value keeps its default"), Loaded->bLogPawnDestroyed);
	TestEqual(TEXT("Hitch threshold"), Loaded->HitchThresholdMs, 55.0f);
	TestTrue(TEXT("Keep nodes"), Loaded->bKeepNodesInCookedBuilds);
	return true;
}

#endif
