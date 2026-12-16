// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "SReprologBookmarks.h"

#include "Brushes/SlateDynamicImageBrush.h"
#include "Editor.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "ImageUtils.h"
#include "Misc/MessageDialog.h"
#include "Misc/PackageName.h"
#include "ReprologBookmark.h"
#include "ReprologBookmarkActions.h"
#include "ReprologPlayFrom.h"
#include "ReprologSettings.h"
#include "Styling/AppStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "ReprologBookmarks"

namespace
{
	const FName TimeColumn(TEXT("Time"));
	const FName MapColumn(TEXT("Map"));
	const FName NoteColumn(TEXT("Note"));

	void ShowError(const FText& Text)
	{
		FNotificationInfo Info(Text);
		Info.ExpireDuration = 5.0f;
		if (const TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(SNotificationItem::CS_Fail);
		}
	}

	class SBookmarkRow final : public SMultiColumnTableRow<TSharedPtr<FReprologBookmark>>
	{
	public:
		SLATE_BEGIN_ARGS(SBookmarkRow) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& Owner, const TSharedPtr<FReprologBookmark>& InItem)
		{
			Item = InItem;
			SMultiColumnTableRow::Construct(FSuperRowType::FArguments().Padding(FMargin(2.0f, 4.0f)), Owner);
		}

		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
		{
			const TSharedRef<STextBlock> Text = SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis);
			if (Column == TimeColumn)
			{
				Text->SetText(FText::AsDateTime(Item->CreatedUtc, EDateTimeStyle::Short, EDateTimeStyle::Medium));
			}
			else if (Column == MapColumn)
			{
				Text->SetText(FText::FromString(FPackageName::GetShortName(Item->Map)));
				Text->SetToolTipText(FText::FromString(Item->Map));
			}
			else
			{
				Text->SetText(TAttribute<FText>::CreateLambda([Bookmark = Item] { return FText::FromString(Bookmark->Note.Replace(TEXT("\r"), TEXT("")).Replace(TEXT("\n"), TEXT(" "))); }));
			}
			return SNew(SBox).VAlign(VAlign_Center).Padding(4.0f, 0.0f)[Text];
		}

	private:
		TSharedPtr<FReprologBookmark> Item;
	};
}

void SReprologBookmarks::Construct(const FArguments& InArgs)
{
	Directory = InArgs._Directory;

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f)
		[
			MakeBugItGoBar()
		]
		+ SVerticalBox::Slot().FillHeight(1.0f)
		[
			SNew(SSplitter)
			+ SSplitter::Slot().Value(0.45f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SAssignNew(List, SListView<FItem>)
					.ListItemsSource(&Items)
					.SelectionMode(ESelectionMode::Single)
					.OnGenerateRow(this, &SReprologBookmarks::MakeRow)
					.OnSelectionChanged(this, &SReprologBookmarks::OnSelected)
					.OnMouseButtonDoubleClick_Lambda([this](FItem) { if (CanGo()) { OnGo(); } })
					.HeaderRow
					(
						SNew(SHeaderRow)
						+ SHeaderRow::Column(TimeColumn).DefaultLabel(LOCTEXT("Time", "Time")).FillWidth(0.35f)
						+ SHeaderRow::Column(MapColumn).DefaultLabel(LOCTEXT("Map", "Map")).FillWidth(0.3f)
						+ SHeaderRow::Column(NoteColumn).DefaultLabel(LOCTEXT("Note", "Note")).FillWidth(0.35f)
					)
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(16.0f)
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Justification(ETextJustify::Center)
					.Visibility_Lambda([this] { return Items.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					.Text_Lambda([] { return FText::Format(LOCTEXT("Empty", "No bookmarks yet. Press {0} while the game is running."), GetDefault<UReprologSettings>()->BookmarkKey.GetDisplayName()); })
				]
			]
			+ SSplitter::Slot().Value(0.55f)
			[
				MakeDetails()
			]
		]
	];

	Refresh();
	// New bookmarks appear while the window is open.
	RegisterActiveTimer(1.0f, FWidgetActiveTimerDelegate::CreateSP(this, &SReprologBookmarks::CheckDirectory));
}

SReprologBookmarks::~SReprologBookmarks()
{
	SaveNote();
}

TSharedRef<SWidget> SReprologBookmarks::MakeBugItGoBar()
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0.0f, 0.0f, 4.0f, 0.0f)
		[
			SAssignNew(PasteBox, SEditableTextBox)
			.HintText(LOCTEXT("PasteHint", "Paste a BugItGo line to play from that place in the open map"))
			.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Type)
			{
				if (Type == ETextCommit::OnEnter && GetPasteProblem().IsEmpty())
				{
					OnPlayPasted();
				}
			})
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SButton)
			.Text(LOCTEXT("PlayPasted", "Play"))
			.IsEnabled_Lambda([this] { return GetPasteProblem().IsEmpty(); })
			.ToolTipText_Lambda([this] { const FText Problem = GetPasteProblem(); return Problem.IsEmpty() ? LOCTEXT("PlayPastedTip", "Starts Play In Editor at this place.") : Problem; })
			.OnClicked(this, &SReprologBookmarks::OnPlayPasted)
		];
}

TSharedRef<SWidget> SReprologBookmarks::MakeDetails()
{
	const auto HasSelection = [this] { return Selected.IsValid(); };
	return SNew(SVerticalBox)
		.Visibility_Lambda([this] { return Selected ? EVisibility::Visible : EVisibility::Hidden; })
		+ SVerticalBox::Slot().FillHeight(0.55f).Padding(8.0f)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
			[
				SNew(SImage)
				.Image_Lambda([this]() -> const FSlateBrush* { return Screenshot.Get(); })
				.Visibility_Lambda([this] { return Screenshot ? EVisibility::Visible : EVisibility::Collapsed; })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f, 0.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton).Text(LOCTEXT("Go", "Go to Location")).ButtonStyle(FAppStyle::Get(), "PrimaryButton").ToolTipText(this, &SReprologBookmarks::GetGoToolTip).IsEnabled(this, &SReprologBookmarks::CanGo).OnClicked(this, &SReprologBookmarks::OnGo)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton).Text(LOCTEXT("PlayHere", "Play from Here")).ToolTipText(this, &SReprologBookmarks::GetPlayToolTip).IsEnabled(this, &SReprologBookmarks::CanGo).OnClicked(this, &SReprologBookmarks::OnPlay)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton).Text(LOCTEXT("Copy", "Copy BugItGo")).ToolTipText(LOCTEXT("CopyTip", "Copies a console command that goes to this place in the open map.")).IsEnabled_Lambda(HasSelection).OnClicked(this, &SReprologBookmarks::OnCopy)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SButton).Text(LOCTEXT("Show", "Show File")).IsEnabled_Lambda(HasSelection).OnClicked(this, &SReprologBookmarks::OnShowFile)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(LOCTEXT("Delete", "Delete")).IsEnabled_Lambda(HasSelection).OnClicked(this, &SReprologBookmarks::OnDelete)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().MaxHeight(90.0f).Padding(8.0f, 8.0f, 8.0f, 0.0f)
		[
			SAssignNew(NoteBox, SMultiLineEditableTextBox)
			.HintText(LOCTEXT("NoteHint", "Note: what went wrong?"))
			.AutoWrapText(true)
			.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type) { SaveNote(); })
		]
		+ SVerticalBox::Slot().FillHeight(0.35f).Padding(8.0f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SNew(STextBlock).AutoWrapText(true).Text(this, &SReprologBookmarks::GetDetails)
			]
		];
}

TSharedRef<ITableRow> SReprologBookmarks::MakeRow(FItem Item, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(SBookmarkRow, Owner, Item);
}

TArray<FString> SReprologBookmarks::FindFiles() const
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.json")), true, false);
	Files.Sort();
	return Files;
}

EActiveTimerReturnType SReprologBookmarks::CheckDirectory(double CurrentTime, float DeltaTime)
{
	if (FindFiles() != KnownFiles)
	{
		Refresh();
	}
	return EActiveTimerReturnType::Continue;
}

void SReprologBookmarks::Refresh()
{
	SaveNote();
	const FString SelectedId = Selected ? Selected->Id : FString();
	KnownFiles = FindFiles();
	Items.Reset();
	for (const TSharedRef<FReprologBookmark>& Bookmark : ReprologBookmarkActions::LoadAll(Directory))
	{
		Items.Add(Bookmark);
	}
	List->RequestListRefresh();

	const FItem* Same = Items.FindByPredicate([&SelectedId](const FItem& Item) { return Item->Id == SelectedId; });
	Selected = nullptr;
	if (Same || !Items.IsEmpty())
	{
		List->SetSelection(Same ? *Same : Items[0]);
	}
	else
	{
		List->ClearSelection();
		Screenshot = nullptr;
	}
}

void SReprologBookmarks::OnSelected(FItem Item, ESelectInfo::Type SelectInfo)
{
	if (Item == Selected)
	{
		return;
	}
	SaveNote();
	Selected = Item;
	NoteBox->SetText(FText::FromString(Selected ? Selected->Note : FString()));
	LoadScreenshot();
}

void SReprologBookmarks::SaveNote()
{
	const FString Note = NoteBox ? NoteBox->GetText().ToString() : FString();
	if (!Selected || Note == Selected->Note)
	{
		return;
	}
	if (ReprologBookmarkActions::SetNote(Directory, Selected->Id, Note))
	{
		Selected->Note = Note;
	}
	else if (IFileManager::Get().FileExists(*(Directory / Selected->Id + TEXT(".json"))))
	{
		ShowError(LOCTEXT("NoteFailed", "The note was not saved."));
	}
}

void SReprologBookmarks::LoadScreenshot()
{
	Screenshot = nullptr;
	const FString File = Selected ? ReprologBookmarkActions::GetScreenshotFile(Directory, *Selected) : FString();
	FImage Image;
	if (!File.IsEmpty() && IFileManager::Get().FileExists(*File) && FImageUtils::LoadImage(*File, Image))
	{
		Image.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		// The renderer keeps textures by name.
		static int32 Serial = 0;
		Screenshot = FSlateDynamicImageBrush::CreateWithImageData(FName(TEXT("ReprologBookmark"), ++Serial), FVector2D(Image.SizeX, Image.SizeY), TArray<uint8>(Image.RawData));
	}
}

FText SReprologBookmarks::GetDetails() const
{
	if (!Selected)
	{
		return FText::GetEmpty();
	}
	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("Map: %s"), *Selected->Map));
	Lines.Add(FString::Printf(TEXT("Game time: %.1f s, frame %lld"), Selected->GameTime, Selected->Frame));
	if (!Selected->PawnClass.IsEmpty())
	{
		Lines.Add(FString::Printf(TEXT("Pawn: %s at X=%.0f Y=%.0f Z=%.0f"), *FPackageName::ObjectPathToObjectName(Selected->PawnClass), Selected->PawnLocation.X, Selected->PawnLocation.Y, Selected->PawnLocation.Z));
	}
	for (const FReprologBookmarkValue& Value : Selected->Values)
	{
		Lines.Add(FString::Printf(TEXT("%s: %s (%s)"), *Value.Name, *Value.Value, *Value.Owner));
	}
	for (const TPair<FString, FString>& Context : Selected->Contexts)
	{
		Lines.Add(FString::Printf(TEXT("%s: %s"), *Context.Key, *Context.Value));
	}
	Lines.Add(FString::Printf(TEXT("Engine %s, %s, project version %s"), *Selected->Engine, *Selected->Build, *Selected->ProjectVersion));
	return FText::FromString(FString::Join(Lines, TEXT("\n")));
}

bool SReprologBookmarks::CanGo() const
{
	return Selected && ReprologBookmarkActions::GetProblem(*Selected).IsEmpty();
}

FText SReprologBookmarks::GetGoToolTip() const
{
	const FText Problem = Selected ? ReprologBookmarkActions::GetProblem(*Selected) : FText::GetEmpty();
	return Problem.IsEmpty() ? LOCTEXT("GoTip", "Opens the map and moves the level viewport to what the player saw.") : Problem;
}

FText SReprologBookmarks::GetPlayToolTip() const
{
	const FText Problem = Selected ? ReprologBookmarkActions::GetProblem(*Selected) : FText::GetEmpty();
	return Problem.IsEmpty() ? LOCTEXT("PlayTip", "Opens the map and starts Play In Editor where the pawn was. Only the position and the view are restored, not the rest of the game.") : Problem;
}

FText SReprologBookmarks::GetPasteProblem() const
{
	if (GEditor->PlayWorld || GEditor->IsPlaySessionInProgress())
	{
		return LOCTEXT("Playing", "Stop Play In Editor first.");
	}
	ReprologPlayFrom::FPlace Place;
	return PasteBox && ReprologPlayFrom::ParseBugItGo(PasteBox->GetText().ToString(), Place) ? FText::GetEmpty() : LOCTEXT("BadLine", "Paste a line such as: BugItGo 100 200 300 0 90 0");
}

FReply SReprologBookmarks::OnPlay()
{
	SaveNote();
	if (Selected)
	{
		ReprologPlayFrom::Start(*Selected);
	}
	return FReply::Handled();
}

FReply SReprologBookmarks::OnPlayPasted()
{
	ReprologPlayFrom::FPlace Place;
	if (ReprologPlayFrom::ParseBugItGo(PasteBox->GetText().ToString(), Place))
	{
		ReprologPlayFrom::Start(Place);
	}
	return FReply::Handled();
}

FReply SReprologBookmarks::OnGo()
{
	SaveNote();
	if (Selected)
	{
		ReprologBookmarkActions::GoTo(*Selected);
	}
	return FReply::Handled();
}

FReply SReprologBookmarks::OnCopy()
{
	if (Selected)
	{
		FPlatformApplicationMisc::ClipboardCopy(*Selected->GetBugItGo());
	}
	return FReply::Handled();
}

FReply SReprologBookmarks::OnShowFile()
{
	if (Selected)
	{
		FPlatformProcess::ExploreFolder(*(Directory / Selected->Id + TEXT(".json")));
	}
	return FReply::Handled();
}

FReply SReprologBookmarks::OnDelete()
{
	if (Selected && FMessageDialog::Open(EAppMsgType::YesNo, LOCTEXT("DeleteQuestion", "Delete this bookmark and its screenshot? This cannot be undone.")) == EAppReturnType::Yes)
	{
		if (!ReprologBookmarkActions::Delete(Directory, *Selected))
		{
			ShowError(LOCTEXT("DeleteFailed", "The bookmark was not deleted."));
		}
		Refresh();
	}
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
