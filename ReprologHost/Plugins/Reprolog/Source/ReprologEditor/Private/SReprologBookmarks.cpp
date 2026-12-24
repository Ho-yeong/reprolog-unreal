// Copyright 2026 STUDIO3F. Licensed under the Apache License, Version 2.0.

#include "SReprologBookmarks.h"

#include "Async/Async.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/MessageDialog.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "ReprologBookmark.h"
#include "ReprologBookmarkActions.h"
#include "ReprologEditorSettings.h"
#include "ReprologPlayFrom.h"
#include "ReprologSettings.h"
#include "Styling/AppStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "ReprologBookmarks"

namespace
{
	constexpr float ThumbnailWidth = 96.0f;
	constexpr float ThumbnailHeight = 54.0f;

	void ShowError(const FText& Text)
	{
		FNotificationInfo Info(Text);
		Info.ExpireDuration = 5.0f;
		if (const TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(SNotificationItem::CS_Fail);
		}
	}

	TSharedPtr<FSlateDynamicImageBrush> MakeBrush(const FImage& Image)
	{
		// The renderer keeps textures by name.
		static int32 Serial = 0;
		return FSlateDynamicImageBrush::CreateWithImageData(FName(TEXT("ReprologBookmark"), ++Serial), FVector2D(Image.SizeX, Image.SizeY), TArray<uint8>(Image.RawData));
	}

	void AddInfo(SGridPanel& Grid, int32& Row, const FText& Name, const FString& Value, const FString& ToolTip = FString())
	{
		Grid.AddSlot(0, Row).Padding(0.0f, 2.0f, 16.0f, 2.0f)
		[
			SNew(STextBlock).Text(Name).ColorAndOpacity(FSlateColor::UseSubduedForeground())
		];
		Grid.AddSlot(1, Row).Padding(0.0f, 2.0f)
		[
			SNew(STextBlock).Text(FText::FromString(Value)).ToolTipText(FText::FromString(ToolTip)).AutoWrapText(true)
		];
		++Row;
	}

	FString ToText(const FVector& Location)
	{
		return FString::Printf(TEXT("%.0f, %.0f, %.0f"), Location.X, Location.Y, Location.Z);
	}
}

void SReprologBookmarks::Construct(const FArguments& InArgs)
{
	Directory = InArgs._Directory;
	// Pictures are read on worker threads, which cannot load a module.
	FModuleManager::Get().LoadModule(TEXT("ImageWrapper"));

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			MakeKeyNotice()
		]
		+ SVerticalBox::Slot().FillHeight(1.0f)
		[
			SAssignNew(Splitter, SSplitter)
			+ SSplitter::Slot().Value(0.4f)
			[
				MakeList()
			]
			+ SSplitter::Slot().Value(0.6f)
			[
				MakeDetails()
			]
		]
	];

	Refresh();
	// New bookmarks appear while the window is open.
	RegisterActiveTimer(1.0f, FWidgetActiveTimerDelegate::CreateSPLambda(this, [this](double, float)
	{
		Update();
		return EActiveTimerReturnType::Continue;
	}));
}

SReprologBookmarks::~SReprologBookmarks()
{
	SaveNote();
}

void SReprologBookmarks::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// In a tall window the details go below the list.
	const auto Size = AllottedGeometry.GetLocalSize();
	const EOrientation Wanted = Size.Y > Size.X ? Orient_Vertical : Orient_Horizontal;
	if (Wanted != Splitter->GetOrientation())
	{
		Splitter->SetOrientation(Wanted);
	}
}

TSharedRef<SWidget> SReprologBookmarks::MakeKeyNotice()
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("Brushes.Header"))
		.Padding(FMargin(8.0f, 6.0f))
		.Visibility_Lambda([] { return GetDefault<UReprologEditorSettings>()->bRecordKeyNames ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SImage).Image(FAppStyle::GetBrush("Icons.WarningWithColor"))
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8.0f, 0.0f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text(LOCTEXT("KeyNotice", "Key names are recorded in Play In Editor."))
				.ToolTipText(LOCTEXT("KeyNoticeTip", "Only while the Reprolog app is running and the game has the focus. The setting is in Editor Preferences > Plugins > Reprolog."))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SButton)
				.Text(LOCTEXT("TurnOffKeys", "Turn Off"))
				.OnClicked_Lambda([]
				{
					UReprologEditorSettings::TurnOffKeyNames();
					return FReply::Handled();
				})
			]
		];
}

TSharedRef<SWidget> SReprologBookmarks::MakeList()
{
	return SNew(SBorder).BorderImage(FAppStyle::GetBrush("Brushes.Recessed")).Padding(0.0f)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f)
		[
			SNew(SSearchBox)
			.HintText(LOCTEXT("SearchHint", "Search maps and notes"))
			.OnTextChanged_Lambda([this](const FText& Text) { SetSearch(Text.ToString()); })
		]
		+ SVerticalBox::Slot().FillHeight(1.0f)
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
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(16.0f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Justification(ETextJustify::Center)
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.Visibility_Lambda([this] { return Items.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				.Text(this, &SReprologBookmarks::GetEmptyText)
			]
		]
	];
}

TSharedRef<ITableRow> SReprologBookmarks::MakeRow(FItem Item, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(STableRow<FItem>, Owner).Padding(FMargin(8.0f, 4.0f))
	[
		SNew(SHorizontalBox)
		.ToolTipText(FText::FromString(Item->Map))
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(ThumbnailWidth).HeightOverride(ThumbnailHeight)
			[
				SNew(SImage).Image_Lambda([this, Item]
				{
					const FSlateBrush* Thumbnail = GetThumbnail(*Item);
					return Thumbnail ? Thumbnail : FAppStyle::GetBrush("Brushes.Header");
				})
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(10.0f, 0.0f, 0.0f, 0.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle("NormalFontBold"))
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Text(FText::FromString(FPackageName::GetShortName(Item->Map)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
			[
				SNew(STextBlock)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Visibility_Lambda([Item] { return Item->Note.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
				.Text_Lambda([Item] { return FText::FromString(Item->Note.Replace(TEXT("\r"), TEXT("")).Replace(TEXT("\n"), TEXT(" "))); })
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle("SmallFont"))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Text_Lambda([Item] { return ReprologBookmarkActions::GetAge(Item->CreatedUtc, FDateTime::UtcNow()); })
			]
		]
	];
}

TSharedRef<SWidget> SReprologBookmarks::MakeIconButton(FName Icon, const FText& ToolTip, FReply (SReprologBookmarks::*OnClicked)())
{
	return SNew(SButton)
		.ButtonStyle(FAppStyle::Get(), "SimpleButton")
		.ToolTipText(ToolTip)
		.OnClicked(this, OnClicked)
		.VAlign(VAlign_Center)
		[
			SNew(SImage).Image(FAppStyle::GetBrush(Icon)).DesiredSizeOverride(FVector2D(16.0, 16.0)).ColorAndOpacity(FSlateColor::UseForeground())
		];
}

TSharedRef<SWidget> SReprologBookmarks::MakeDetails()
{
	return SNew(SBorder).BorderImage(FAppStyle::GetBrush("Brushes.Panel")).Padding(0.0f)
	[
		SAssignNew(Details, SScrollBox)
		.Visibility_Lambda([this] { return Selected ? EVisibility::Visible : EVisibility::Hidden; })
		+ SScrollBox::Slot()
		[
			SNew(SBox).HeightOverride(this, &SReprologBookmarks::GetScreenshotHeight)
			[
				SNew(SBorder).BorderImage(FAppStyle::GetBrush("Brushes.Recessed")).Padding(0.0f).HAlign(HAlign_Center)
				[
					// Never collapsed: a collapsed picture stayed collapsed when the first bookmark came while the window was open.
					SNew(SBox).WidthOverride(this, &SReprologBookmarks::GetScreenshotWidth)
					[
						SAssignNew(ScreenshotImage, SImage)
						.Image_Lambda([this]() -> const FSlateBrush* { return Screenshot.Get(); })
						.Visibility(EVisibility::HitTestInvisible)
					]
				]
			]
		]
		+ SScrollBox::Slot().Padding(12.0f, 12.0f, 12.0f, 0.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).OverflowPolicy(ETextOverflowPolicy::Ellipsis).Text(this, &SReprologBookmarks::GetTitle)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(this, &SReprologBookmarks::GetTime)
			]
		]
		+ SScrollBox::Slot().Padding(12.0f, 10.0f, 12.0f, 0.0f)
		[
			SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.0, 4.0))
			+ SWrapBox::Slot()
			[
				SNew(SButton).Text(LOCTEXT("Go", "Go to Location")).ButtonStyle(FAppStyle::Get(), "PrimaryButton").ToolTipText(this, &SReprologBookmarks::GetGoToolTip).IsEnabled(this, &SReprologBookmarks::CanGo).OnClicked(this, &SReprologBookmarks::OnGo)
			]
			+ SWrapBox::Slot()
			[
				SNew(SButton).Text(LOCTEXT("PlayHere", "Play from Here")).ToolTipText(this, &SReprologBookmarks::GetPlayToolTip).IsEnabled(this, &SReprologBookmarks::CanGo).OnClicked(this, &SReprologBookmarks::OnPlay)
			]
			+ SWrapBox::Slot().VAlign(VAlign_Center).Padding(4.0f, 0.0f)
			[
				SNew(SCheckBox)
				.ToolTipText(LOCTEXT("RestoreTip", "Play from Here also puts the bookmark's player values back, such as Health, and calls ReprologRestore in your game. Only in a single player game or on the server."))
				.IsChecked_Lambda([] { return GetDefault<UReprologEditorSettings>()->bRestoreValues ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([](ECheckBoxState State)
				{
					UReprologEditorSettings* Settings = GetMutableDefault<UReprologEditorSettings>();
					Settings->bRestoreValues = State == ECheckBoxState::Checked;
					Settings->SaveConfig();
				})
				[
					SNew(STextBlock).Text(LOCTEXT("Restore", "Restore values"))
				]
			]
			+ SWrapBox::Slot().VAlign(VAlign_Center)
			[
				MakeIconButton("GenericCommands.Copy", LOCTEXT("CopyTip", "Copy BugItGo: a console command that goes to this place in the open map."), &SReprologBookmarks::OnCopy)
			]
			+ SWrapBox::Slot().VAlign(VAlign_Center)
			[
				MakeIconButton("Icons.FolderOpen", LOCTEXT("ShowTip", "Show the bookmark's files."), &SReprologBookmarks::OnShowFile)
			]
			+ SWrapBox::Slot().VAlign(VAlign_Center)
			[
				MakeIconButton("Icons.Delete", LOCTEXT("DeleteTip", "Delete this bookmark."), &SReprologBookmarks::OnDelete)
			]
		]
		+ SScrollBox::Slot().Padding(12.0f, 10.0f, 12.0f, 0.0f)
		[
			SNew(SBox).MinDesiredHeight(48.0f).MaxDesiredHeight(120.0f)
			[
				SAssignNew(NoteBox, SMultiLineEditableTextBox)
				.HintText(LOCTEXT("NoteHint", "Note: what went wrong?"))
				.AutoWrapText(true)
				.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type) { SaveNote(); })
			]
		]
		+ SScrollBox::Slot().Padding(12.0f, 10.0f, 12.0f, 8.0f)
		[
			SAssignNew(Info, SGridPanel).FillColumn(1, 1.0f)
		]
		+ SScrollBox::Slot().Padding(4.0f, 0.0f, 12.0f, 12.0f)
		[
			SNew(SExpandableArea)
			.InitiallyCollapsed(true)
			.BorderImage(FAppStyle::GetBrush("NoBorder"))
			.BodyBorderImage(FAppStyle::GetBrush("NoBorder"))
			.HeaderContent()
			[
				SNew(STextBlock).Text(LOCTEXT("More", "More"))
			]
			.BodyContent()
			[
				SAssignNew(MoreInfo, SGridPanel).FillColumn(1, 1.0f)
			]
		]
	];
}

TArray<FString> SReprologBookmarks::FindFiles() const
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.json")), true, false);
	Files.Sort();
	return Files;
}

void SReprologBookmarks::Update()
{
	for (const FString& Id : MissingThumbnails)
	{
		Thumbnails.Remove(Id);
	}
	MissingThumbnails.Reset();
	if (FindFiles() != KnownFiles)
	{
		Refresh();
	}
	else if (bScreenshotMissing)
	{
		LoadScreenshot();
	}
}

void SReprologBookmarks::Refresh()
{
	SaveNote();
	KnownFiles = FindFiles();
	AllItems.Reset();
	TSet<FString> Ids;
	for (const TSharedRef<FReprologBookmark>& Bookmark : ReprologBookmarkActions::LoadAll(Directory))
	{
		AllItems.Add(Bookmark);
		Ids.Add(Bookmark->Id);
	}
	for (auto It = Thumbnails.CreateIterator(); It; ++It)
	{
		if (!Ids.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
	ShowMatches();
}

void SReprologBookmarks::SetSearch(const FString& InSearch)
{
	SaveNote();
	Search = InSearch;
	ShowMatches();
}

void SReprologBookmarks::ShowMatches()
{
	const FString SelectedId = Selected ? Selected->Id : FString();
	Items = AllItems.FilterByPredicate([this](const FItem& Item) { return ReprologBookmarkActions::Matches(*Item, Search); });
	List->RequestListRefresh();

	const FItem* Same = Items.FindByPredicate([&SelectedId](const FItem& Item) { return Item->Id == SelectedId; });
	if (Items.IsEmpty())
	{
		List->ClearSelection();
		OnSelected(nullptr, ESelectInfo::Direct);
	}
	else
	{
		const FItem Next = Same ? *Same : Items[0];
		List->SetSelection(Next);
		OnSelected(Next, ESelectInfo::Direct);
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
	FillInfo();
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
	bScreenshotMissing = !File.IsEmpty() && !IFileManager::Get().FileExists(*File);
	FImage Image;
	if (!File.IsEmpty() && !bScreenshotMissing && FImageUtils::LoadImage(*File, Image))
	{
		Image.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		Screenshot = MakeBrush(Image);
	}
}

const FSlateBrush* SReprologBookmarks::GetThumbnail(const FReprologBookmark& Bookmark)
{
	if (const TSharedPtr<FSlateDynamicImageBrush>* Found = Thumbnails.Find(Bookmark.Id))
	{
		return Found->Get();
	}
	Thumbnails.Add(Bookmark.Id);
	const FString File = ReprologBookmarkActions::GetScreenshotFile(Directory, Bookmark);
	if (File.IsEmpty())
	{
		return nullptr;
	}
	if (!IFileManager::Get().FileExists(*File))
	{
		MissingThumbnails.Add(Bookmark.Id);
		return nullptr;
	}
	Async(EAsyncExecution::ThreadPool, [File, Id = Bookmark.Id, WeakThis = TWeakPtr<SReprologBookmarks>(SharedThis(this))]
	{
		FImage Full;
		if (!FImageUtils::LoadImage(*File, Full) || Full.SizeX <= 0 || Full.SizeY <= 0)
		{
			return;
		}
		// Twice the size on screen, for high DPI monitors. What does not fit the shape is cut off on both sides.
		const int32 Width = FMath::RoundToInt32(ThumbnailWidth * 2.0f);
		const int32 Height = FMath::RoundToInt32(ThumbnailHeight * 2.0f);
		const double Scale = FMath::Max(static_cast<double>(Width) / Full.SizeX, static_cast<double>(Height) / Full.SizeY);
		FImage Scaled;
		FImageCore::ResizeImageAllocDest(Full, Scaled, FMath::Max(Width, FMath::RoundToInt32(Full.SizeX * Scale)), FMath::Max(Height, FMath::RoundToInt32(Full.SizeY * Scale)), ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		FImage Small(Width, Height, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		const int32 Left = (Scaled.SizeX - Width) / 2;
		const int32 Top = (Scaled.SizeY - Height) / 2;
		for (int32 Y = 0; Y < Height; ++Y)
		{
			FMemory::Memcpy(&Small.AsBGRA8()[static_cast<int64>(Y) * Width], &Scaled.AsBGRA8()[static_cast<int64>(Top + Y) * Scaled.SizeX + Left], Width * sizeof(FColor));
		}
		AsyncTask(ENamedThreads::GameThread, [Small = MoveTemp(Small), Id, WeakThis]
		{
			if (const TSharedPtr<SReprologBookmarks> This = WeakThis.Pin())
			{
				if (TSharedPtr<FSlateDynamicImageBrush>* Found = This->Thumbnails.Find(Id))
				{
					*Found = MakeBrush(Small);
				}
			}
		});
	});
	return nullptr;
}

void SReprologBookmarks::FillInfo()
{
	Info->ClearChildren();
	MoreInfo->ClearChildren();
	if (!Selected)
	{
		return;
	}
	int32 Row = 0;
	AddInfo(*Info, Row, LOCTEXT("GameTime", "Game time"), FString::Printf(TEXT("%.1f s"), Selected->GameTime));
	if (!Selected->PawnClass.IsEmpty())
	{
		AddInfo(*Info, Row, LOCTEXT("PawnLocation", "Pawn location"), ToText(Selected->PawnLocation));
	}
	for (const FReprologBookmarkValue& Value : Selected->Values)
	{
		AddInfo(*Info, Row, FText::FromString(Value.Name), Value.Value, Value.Owner);
	}
	for (const TPair<FString, FString>& Context : Selected->Contexts)
	{
		AddInfo(*Info, Row, FText::FromString(Context.Key), Context.Value);
	}

	Row = 0;
	AddInfo(*MoreInfo, Row, LOCTEXT("MapPath", "Map"), Selected->Map);
	if (!Selected->PawnClass.IsEmpty())
	{
		AddInfo(*MoreInfo, Row, LOCTEXT("PawnClass", "Pawn class"), FPackageName::ObjectPathToObjectName(Selected->PawnClass), Selected->PawnClass);
	}
	AddInfo(*MoreInfo, Row, LOCTEXT("CameraLocation", "Camera location"), ToText(Selected->CameraLocation));
	AddInfo(*MoreInfo, Row, LOCTEXT("Frame", "Frame"), LexToString(Selected->Frame));
	AddInfo(*MoreInfo, Row, LOCTEXT("ProjectVersion", "Project version"), Selected->ProjectVersion);
	AddInfo(*MoreInfo, Row, LOCTEXT("Build", "Build"), Selected->Build);
	AddInfo(*MoreInfo, Row, LOCTEXT("Engine", "Engine"), Selected->Engine);
}

FOptionalSize SReprologBookmarks::GetScreenshotHeight() const
{
	if (!Screenshot || !Details)
	{
		return 0.0f;
	}
	// As wide as the panel, but never so tall that the buttons are out of sight.
	const auto Panel = Details->GetTickSpaceGeometry().GetLocalSize();
	const auto Image = Screenshot->GetImageSize();
	return static_cast<float>(FMath::Min(Panel.X * Image.Y / Image.X, Panel.Y * 0.6));
}

FOptionalSize SReprologBookmarks::GetScreenshotWidth() const
{
	if (!Screenshot)
	{
		return 0.0f;
	}
	const auto Image = Screenshot->GetImageSize();
	return static_cast<float>(GetScreenshotHeight().Get() * Image.X / Image.Y);
}

FVector2D SReprologBookmarks::GetShownScreenshotSize() const
{
	return ScreenshotImage && ScreenshotImage->GetVisibility().IsVisible() ? FVector2D(ScreenshotImage->GetTickSpaceGeometry().GetLocalSize()) : FVector2D::ZeroVector;
}

FText SReprologBookmarks::GetEmptyText() const
{
	return AllItems.IsEmpty()
		? FText::Format(LOCTEXT("Empty", "No bookmarks yet. Press {0} while the game is running."), GetDefault<UReprologSettings>()->BookmarkKey.GetDisplayName())
		: LOCTEXT("NoMatch", "No bookmark matches the search.");
}

FText SReprologBookmarks::GetTitle() const
{
	return Selected ? FText::FromString(FPackageName::GetShortName(Selected->Map)) : FText::GetEmpty();
}

FText SReprologBookmarks::GetTime() const
{
	return Selected ? FText::AsDateTime(Selected->CreatedUtc, EDateTimeStyle::Medium, EDateTimeStyle::Short) : FText::GetEmpty();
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
	return Problem.IsEmpty() ? (GetDefault<UReprologEditorSettings>()->bRestoreValues
		? LOCTEXT("PlayRestoreTip", "Opens the map and starts Play In Editor where the pawn was, then puts the player values back and calls ReprologRestore in your game.")
		: LOCTEXT("PlayTip", "Opens the map and starts Play In Editor where the pawn was. Only the position and the view are restored. Turn on Restore values to put the player values back.")) : Problem;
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
