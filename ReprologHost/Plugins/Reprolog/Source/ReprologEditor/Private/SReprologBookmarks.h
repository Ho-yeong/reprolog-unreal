// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

class SGridPanel;
class SMultiLineEditableTextBox;
class SSplitter;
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
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	/** Reads the directory again and keeps the selection. */
	void Refresh();

	/** Picks up files that appeared or disappeared since the last time. */
	void Update();

	/** Shows only the bookmarks that match. */
	void SetSearch(const FString& InSearch);

	int32 GetNumShown() const { return Items.Num(); }
	bool HasScreenshot() const { return Screenshot.IsValid(); }

	/** How large the selected screenshot is on screen. Zero when it is not shown. */
	FVector2D GetShownScreenshotSize() const;

private:
	using FItem = TSharedPtr<FReprologBookmark>;

	TSharedRef<SWidget> MakeKeyNotice();
	TSharedRef<SWidget> MakeList();
	TSharedRef<SWidget> MakeDetails();
	TSharedRef<SWidget> MakeIconButton(FName Icon, const FText& ToolTip, FReply (SReprologBookmarks::*OnClicked)());
	TSharedRef<ITableRow> MakeRow(FItem Item, const TSharedRef<STableViewBase>& Owner);
	TArray<FString> FindFiles() const;
	void ShowMatches();
	void OnSelected(FItem Item, ESelectInfo::Type SelectInfo);
	void SaveNote();
	void LoadScreenshot();
	void FillInfo();

	/** The small picture for the list. Starts reading it on a worker thread the first time. */
	const FSlateBrush* GetThumbnail(const FReprologBookmark& Bookmark);

	FOptionalSize GetScreenshotHeight() const;
	FOptionalSize GetScreenshotWidth() const;
	FText GetEmptyText() const;
	FText GetTitle() const;
	FText GetTime() const;
	FText GetGoToolTip() const;
	FText GetPlayToolTip() const;
	bool CanGo() const;
	FReply OnGo();
	FReply OnPlay();
	FReply OnCopy();
	FReply OnShowFile();
	FReply OnDelete();

	FString Directory;
	FString Search;
	TArray<FString> KnownFiles;
	TArray<FItem> AllItems;
	TArray<FItem> Items;
	FItem Selected;
	TSharedPtr<SSplitter> Splitter;
	TSharedPtr<SListView<FItem>> List;
	TSharedPtr<SWidget> Details;
	TSharedPtr<SWidget> ScreenshotImage;
	TSharedPtr<SMultiLineEditableTextBox> NoteBox;
	TSharedPtr<SGridPanel> Info;
	TSharedPtr<SGridPanel> MoreInfo;
	TSharedPtr<FSlateDynamicImageBrush> Screenshot;

	/** By bookmark ID. Empty while the picture is being read, or when it cannot be read. */
	TMap<FString, TSharedPtr<FSlateDynamicImageBrush>> Thumbnails;

	/** Bookmarks whose screenshot was not on disk. It is written a moment after the bookmark. */
	TSet<FString> MissingThumbnails;
	bool bScreenshotMissing = false;
};
