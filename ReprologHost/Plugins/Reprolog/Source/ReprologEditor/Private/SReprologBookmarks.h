// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

class SEditableTextBox;
class SMultiLineEditableTextBox;
struct FReprologBookmark;
struct FSlateDynamicImageBrush;

/** The Reprolog Bookmarks window: a list of bookmarks and the details of the selected one. */
class SReprologBookmarks final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SReprologBookmarks) {}
		/** Directory to show. */
		SLATE_ARGUMENT(FString, Directory)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SReprologBookmarks() override;

	/** Reads the directory again and keeps the selection. */
	void Refresh();

private:
	using FItem = TSharedPtr<FReprologBookmark>;

	TSharedRef<ITableRow> MakeRow(FItem Item, const TSharedRef<STableViewBase>& Owner);
	TSharedRef<SWidget> MakeDetails();
	TSharedRef<SWidget> MakeBugItGoBar();
	EActiveTimerReturnType CheckDirectory(double CurrentTime, float DeltaTime);
	TArray<FString> FindFiles() const;
	void OnSelected(FItem Item, ESelectInfo::Type SelectInfo);
	void SaveNote();
	void LoadScreenshot();
	FText GetDetails() const;
	FText GetGoToolTip() const;
	bool CanGo() const;
	FText GetPlayToolTip() const;
	FText GetPasteProblem() const;
	FReply OnGo();
	FReply OnPlay();
	FReply OnPlayPasted();
	FReply OnCopy();
	FReply OnShowFile();
	FReply OnDelete();

	FString Directory;
	TArray<FString> KnownFiles;
	TArray<FItem> Items;
	FItem Selected;
	TSharedPtr<SListView<FItem>> List;
	TSharedPtr<SMultiLineEditableTextBox> NoteBox;
	TSharedPtr<SEditableTextBox> PasteBox;
	TSharedPtr<FSlateDynamicImageBrush> Screenshot;
};
