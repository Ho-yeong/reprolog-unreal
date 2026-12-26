// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "Editor.h"
#include "Framework/Docking/TabManager.h"
#include "Misc/App.h"
#include "Modules/ModuleManager.h"
#include "ReprologBookmark.h"
#include "ReprologEditorSettings.h"
#include "ReprologKeyRecorder.h"
#include "ReprologPackageCheck.h"
#include "ReprologPlayFrom.h"
#include "ReprologSession.h"
#include "ReprologWriter.h"
#include "SReprologBookmarks.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "ReprologEditor"

namespace
{
	const FName BookmarksTab(TEXT("ReprologBookmarks"));
}

class FReprologEditorModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		if (IsRunningCommandlet())
		{
			return;
		}
		// Read again whenever the session is built: at map changes and when the app appears.
		SetReprologKeyNamesQuery([] { return GetDefault<UReprologEditorSettings>()->bRecordKeyNames; });
		// The runtime module of this plugin loads first.
		if (FReprologWriter* Writer = FReprologWriter::Get())
		{
			KeyRecorder = MakeUnique<FReprologKeyRecorder>(*Writer);
		}
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(BookmarksTab, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
		{
			return SNew(SDockTab).TabRole(ETabRole::NomadTab)
			[
				SNew(SReprologBookmarks).Directory(FReprologBookmark::GetDirectory())
			];
		}))
			.SetDisplayName(LOCTEXT("BookmarksTitle", "Reprolog Bookmarks"))
			.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "GraphEditor.Bookmark"))
			.SetMenuType(ETabSpawnerMenuType::Hidden);
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FReprologEditorModule::AddMenu));
		if (!FApp::IsUnattended())
		{
			FEditorDelegates::OnEditorInitialized.AddRaw(this, &FReprologEditorModule::OnEditorInitialized);
		}
	}

	virtual void ShutdownModule() override
	{
		FEditorDelegates::OnEditorInitialized.RemoveAll(this);
		KeyRecorder.Reset();
		SetReprologKeyNamesQuery(nullptr);
		ReprologPlayFrom::Cancel();
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(BookmarksTab);
		}
	}

private:
	TUniquePtr<FReprologKeyRecorder> KeyRecorder;

	void OnEditorInitialized(double Duration)
	{
		ReprologPackageCheck::ShowNotice();
	}

	void AddMenu()
	{
		FToolMenuOwnerScoped Owner(this);
		FToolMenuSection& Section = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools")->FindOrAddSection("Reprolog", LOCTEXT("MenuSection", "Reprolog"));
		Section.AddMenuEntry("ReprologBookmarks", LOCTEXT("BookmarksTitle", "Reprolog Bookmarks"), LOCTEXT("BookmarksTip", "Shows the bug bookmarks of this project and goes to their location."),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "GraphEditor.Bookmark"), FUIAction(FExecuteAction::CreateLambda([] { FGlobalTabmanager::Get()->TryInvokeTab(BookmarksTab); })));
	}
};

IMPLEMENT_MODULE(FReprologEditorModule, ReprologEditor)

#undef LOCTEXT_NAMESPACE
