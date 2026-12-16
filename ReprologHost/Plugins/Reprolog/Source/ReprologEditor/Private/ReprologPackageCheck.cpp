// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "ReprologPackageCheck.h"

#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Interfaces/IProjectManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "PluginDescriptor.h"
#include "ProjectDescriptor.h"
#include "ReprologLog.h"
#include "Styling/AppStyle.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "ReprologPackageCheck"

namespace
{
	const TCHAR* const PluginName = TEXT("Reprolog");
	const TCHAR* const ConfigSection = TEXT("Reprolog");
	const TCHAR* const HideKey = TEXT("bHidePackageNotice");

	void ShowResult(const FText& Text, const FText& Details, const TCHAR* Icon)
	{
		FNotificationInfo Info(Text);
		Info.SubText = Details;
		Info.Image = FAppStyle::GetBrush(Icon);
		Info.ExpireDuration = 10.0f;
		FSlateNotificationManager::Get().AddNotification(Info);
	}
}

bool ReprologPackageCheck::IsLeftOutOfPackages()
{
	const FProjectDescriptor* Project = IProjectManager::Get().GetCurrentProject();
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(PluginName);
	if (!Project || !Plugin || Plugin->GetLoadedFrom() != EPluginLoadedFrom::Project)
	{
		return false;
	}
	// A project with its own targets builds every plugin that is on.
	TArray<FString> Targets;
	IFileManager::Get().FindFiles(Targets, *(FPaths::GameSourceDir() / TEXT("*.Target.cs")), true, false);
	if (!Targets.IsEmpty())
	{
		return false;
	}
	// The question that the engine asks when it packages.
	FText Reason;
	return !IPluginManager::Get().RequiresTempTargetForCodePlugin(Project, TEXT("Win64"), EBuildConfiguration::Development, EBuildTargetType::Game, Reason);
}

bool ReprologPackageCheck::Fix(FText& OutError)
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(PluginName);
	if (!Plugin)
	{
		return false;
	}
	const FPluginDescriptor Before = Plugin->GetDescriptor();
	FPluginDescriptor After = Before;
	After.EnabledByDefault = EPluginEnabledByDefault::Disabled;
	if (!Plugin->UpdateDescriptor(After, OutError))
	{
		return false;
	}
	if (!IProjectManager::Get().SetPluginEnabled(PluginName, true, OutError) || !IProjectManager::Get().SaveCurrentProjectToDisk(OutError))
	{
		// Without the project entry the plugin would be off the next time.
		FText Ignored;
		Plugin->UpdateDescriptor(Before, Ignored);
		return false;
	}
	return true;
}

void ReprologPackageCheck::ShowNotice()
{
	bool bHidden = false;
	GConfig->GetBool(ConfigSection, HideKey, bHidden, GEditorPerProjectIni);
	if (bHidden || !IsLeftOutOfPackages())
	{
		return;
	}
	UE_LOG(LogReprolog, Warning, TEXT("Packaged Development games of this project will not start. Add \"EnabledByDefault\": false to Reprolog.uplugin and turn Reprolog on in Edit > Plugins."));

	const TSharedRef<TWeakPtr<SNotificationItem>> Item = MakeShared<TWeakPtr<SNotificationItem>>();
	const auto Close = [Item]
	{
		if (const TSharedPtr<SNotificationItem> Pinned = Item->Pin())
		{
			Pinned->SetCompletionState(SNotificationItem::CS_None);
			Pinned->ExpireAndFadeout();
		}
	};
	FNotificationInfo Info(LOCTEXT("Notice", "Packaged games will not start with Reprolog"));
	Info.SubText = LOCTEXT("NoticeDetails", "This project has no C++ code, so Unreal leaves Reprolog out of Development builds. Fix updates Reprolog.uplugin and turns Reprolog on in the project file.");
	Info.Image = FAppStyle::GetBrush("Icons.WarningWithColor");
	Info.bFireAndForget = false;
	Info.WidthOverride = 420.0f;
	Info.ButtonDetails.Add(FNotificationButtonInfo(LOCTEXT("Fix", "Fix"), LOCTEXT("FixTip", "Changes Reprolog.uplugin and the .uproject file."), FSimpleDelegate::CreateLambda([Close]
	{
		Close();
		FText Error;
		if (Fix(Error))
		{
			ShowResult(LOCTEXT("Fixed", "Reprolog will be part of Development builds"), LOCTEXT("FixedDetails", "Package the game again. Packaging compiles the plugin, so it needs Visual Studio with the C++ tools."), TEXT("Icons.SuccessWithColor"));
		}
		else
		{
			ShowResult(LOCTEXT("NotFixed", "Reprolog could not change the files"), Error, TEXT("Icons.ErrorWithColor"));
		}
	}), SNotificationItem::CS_None));
	Info.ButtonDetails.Add(FNotificationButtonInfo(LOCTEXT("Later", "Later"), LOCTEXT("LaterTip", "Shows this again the next time the editor starts."), FSimpleDelegate::CreateLambda(Close), SNotificationItem::CS_None));
	Info.ButtonDetails.Add(FNotificationButtonInfo(LOCTEXT("Hide", "Don't Show Again"), LOCTEXT("HideTip", "Hides this for you in this project."), FSimpleDelegate::CreateLambda([Close]
	{
		Close();
		GConfig->SetBool(ConfigSection, HideKey, true, GEditorPerProjectIni);
		GConfig->Flush(false, GEditorPerProjectIni);
	}), SNotificationItem::CS_None));
	*Item = FSlateNotificationManager::Get().AddNotification(Info);
}

#undef LOCTEXT_NAMESPACE
