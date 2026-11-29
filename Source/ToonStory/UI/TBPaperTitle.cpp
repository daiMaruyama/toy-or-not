// Copyright (c) 2026 Mamodou. All Rights Reserved.

#include "UI/TBUIText.h"
#include "UI/TBTitleMenu.h"
#include "UI/TBPaperButtonWidget.h"
#include "UI/TBHelpBadge.h"
#include "ToonStory.h"
#include "UI/Loading/TBLoadingScreenSubsystem.h"
#include "Core/TBSession.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ScrollBox.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/SizeBox.h"
#include "Engine/GameInstance.h"
#include "TBPaperStyle.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/Image.h"
#include "Kismet/KismetSystemLibrary.h"
#include "InputCoreTypes.h"

bool UTBTitleMenu::BuildPaperLayout()
{
	// 見た目は WBP_TitleMenu が持つ。置くべき物が無ければ、エラーを記録して作らない。
	auto* Root = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	UScaleBox* Scale = TitleScale;
	UCanvasPanel* Canvas = TitleCanvas;
	const bool bQuitReady = MenuLayer && QuitOverlay && QuitPrompt && QuitBackButton && QuitEndButton;
	const bool bHelpReady = HelpOverlay && HelpComic && HelpHeading && HelpGoal && HelpToyTab && HelpHumanTab && HelpCloseButton &&
	    HelpBadge1 && HelpBadge2 && HelpBadge3 && HelpSpeech1 && HelpSpeech2 && HelpSpeech3;
	if (!Root || !Scale || !Canvas || !bQuitReady || !bHelpReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_TitleMenu に、BindWidget の部品（Root・TitleScale・TitleCanvas・終了の確認・遊び方）が足りないので、タイトルの画面を作らない"));
		return false;
	}
	PaperFont = TBPaper::Font(this);
	LogoFont = TBPaper::Font(this, TBPaper::EFontRole::Heading);
	// 配置の基準の枠は 1600×900 に固定する。WBP の上書きが効いていなくても、中身の大きさで枠が変わらない。
	if (auto* Size = Cast<USizeBox>(Canvas->GetParent()))
	{
		Size->SetWidthOverride(1600);
		Size->SetHeightOverride(900);
	}
	auto Fill = [&](UWidget* Widget)
	{
		auto* Slot = Root->AddChildToCanvas(Widget);
		Slot->SetAnchors(FAnchors(0, 0, 1, 1));
		Slot->SetOffsets(FMargin(0));
	};
	auto Place = [&](UWidget* Widget, float X, float Y, float W, float H)
	{
		auto* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetPosition(FVector2D(X, Y));
		Slot->SetSize(FVector2D(W, H));
	};
	auto Label = [&](const FText& Text, int32 FontSize, FLinearColor Color, bool Logo = false, FName Name = NAME_None)
	{
		auto* L = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		L->SetText(Text);
		L->SetFont(FSlateFontInfo(Logo ? LogoFont : PaperFont, FontSize));
		L->SetColorAndOpacity(Color);
		L->SetAutoWrapText(true);
		return L;
	};
	// Only the logo and controls slide in over the title sequence.
	Canvas->ClearChildren();
	Canvas->SetClipping(EWidgetClipping::ClipToBounds);
	auto* Sheet = WidgetTree->ConstructWidget<UCanvasPanel>();
	Place(Sheet, 0, 0, 1600, 900);
	TitlePrintSheet = Sheet;
	Canvas = Sheet;
	if (!LogoImage) LogoImage = WidgetTree->ConstructWidget<UImage>();
	LogoImage->SetRenderTransform(FWidgetTransform());
	LogoImage->SetColorAndOpacity(FLinearColor::White);
	LogoImage->SetBrushFromTexture(TBPaper::Art(TEXT("TitleSteamMark")));
	LogoImage->SetVisibility(ESlateVisibility::HitTestInvisible);
	Place(LogoImage, 63, 63, 415, 297);

	auto AddButton = [&](const TCHAR* Name, const FText& Text, float X, float Y, float W)
	{
		auto* B = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), FName(Name));
		B->SetStyle(TBPaper::PrintButtonStyle(TBPaper::PrintCream));
		B->OnHovered.AddDynamic(this, &ThisClass::Hover);
		auto* Caption = Label(Text, 16, TBPaper::PrintInk, true);
		Caption->SetAutoWrapText(false);
		B->SetContent(Caption);
		Place(B, X, Y, W, 44);
		return B;
	};
	auto Rect = [&](UCanvasPanel* Parent, float X, float Y, float W, float H, FLinearColor Color)
	{
		auto* Face = WidgetTree->ConstructWidget<UImage>();
		Face->SetColorAndOpacity(Color);
		Face->SetVisibility(ESlateVisibility::HitTestInvisible);
		auto* Slot = Parent->AddChildToCanvas(Face);
		Slot->SetPosition(FVector2D(X,Y));
		Slot->SetSize(FVector2D(W,H));
		return Face;
	};
	auto TitleButton = [&](UButton* Bound, const TCHAR* Name, const FButtonStyle& Style)
	{
		auto* Button = Bound ? Bound : WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), FName(Name));
		Button->SetVisibility(ESlateVisibility::Visible);
		Button->SetRenderTransform(FWidgetTransform());
		Button->SetColorAndOpacity(FLinearColor::White);
		Button->SetBackgroundColor(FLinearColor::White);
		Button->SetStyle(Style);
		Button->OnHovered.AddUniqueDynamic(this, &ThisClass::Hover);
		return Button;
	};
	auto CoverChoice = [&](UButton* Bound, const TCHAR* Name, const TCHAR* Key, float X, float Y, FLinearColor Color, bool bCompact = false)
	{
		const float W = bCompact ? 140.f : 390.f;
		const float H = bCompact ? 44.f : 61.f;
		const float DetailScale = H / 61.f;
		Rect(Canvas, X + 4 * DetailScale, Y + 5 * DetailScale, W, H, TBPaper::PrintInk);
		FButtonStyle Style = TBPaper::PrintButtonStyle(Color);
		Style.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
		auto* Button = TitleButton(Bound, Name, Style);
		auto* Content = WidgetTree->ConstructWidget<UCanvasPanel>();
		auto* ContentSlot = CastChecked<UButtonSlot>(Button->SetContent(Content));
		ContentSlot->SetHorizontalAlignment(HAlign_Fill);
		ContentSlot->SetVerticalAlignment(VAlign_Fill);
		ContentSlot->SetPadding(FMargin(0));
		auto* Caption = Label(TBText::Get(Key), bCompact ? 16 : 20, TBPaper::PrintInk, true);
		Caption->SetAutoWrapText(false);
		auto* Fit = WidgetTree->ConstructWidget<UScaleBox>();
		Fit->SetStretch(EStretch::ScaleToFit);
		Fit->SetStretchDirection(EStretchDirection::DownOnly);
		Fit->SetContent(Caption);
		CastChecked<UScaleBoxSlot>(Caption->Slot)->SetHorizontalAlignment(HAlign_Left);
		auto* TextSlot = Content->AddChildToCanvas(Fit);
		TextSlot->SetAnchors(FAnchors(0, 0, 1, 1));
		TextSlot->SetOffsets(FMargin(24 * DetailScale, 3, 52 * DetailScale, 3));
		Rect(Content, W - 39 * DetailScale, H * .5f - 4 * DetailScale, 12 * DetailScale, 3 * DetailScale, TBPaper::PrintInk)->SetRenderTransformAngle(45);
		Rect(Content, W - 39 * DetailScale, H * .5f + 3 * DetailScale, 12 * DetailScale, 3 * DetailScale, TBPaper::PrintInk)->SetRenderTransformAngle(-45);
		Place(Button, X, Y, W, H);
		return Button;
	};
	HostButton = CoverChoice(HostButton, TEXT("HostButton"), TEXT("Root.Title.Host"), 80, 496, TBPaper::PrintHoney);
	FindButton = CoverChoice(FindButton, TEXT("FindButton"), TEXT("Root.Title.Find"), 80, 569, TBPaper::PrintCream);
	HelpButton = CoverChoice(HelpButton, TEXT("HelpButton"), TEXT("Root.Title.Help"), 80, 642, TBPaper::PrintCream);
	OptionsButton = CoverChoice(OptionsButton, TEXT("OptionsButton"), TEXT("Options.Title"), 80, 798, TBPaper::PrintCream, true);
	QuitButton = CoverChoice(QuitButton, TEXT("QuitButton"), TEXT("Root.Title.QuitShort"), 234, 798, TBPaper::PrintCream, true);
	StatusText = Label(FText::FromString(TEXT("")), 17, TBPaper::Paper);
	StatusText->SetShadowColorAndOpacity(TBPaper::Ink);
	StatusText->SetShadowOffset(FVector2D(1, 2));
	StatusText->SetWrapTextAt(560.f);
	auto* StatusFit = WidgetTree->ConstructWidget<UScaleBox>();
	StatusFit->SetStretch(EStretch::ScaleToFit);
	StatusFit->SetStretchDirection(EStretchDirection::DownOnly);
	StatusFit->SetVisibility(ESlateVisibility::HitTestInvisible);
	StatusFit->SetContent(StatusText);
	auto* StatusSlot = CastChecked<UScaleBoxSlot>(StatusText->Slot);
	StatusSlot->SetHorizontalAlignment(HAlign_Left);
	StatusSlot->SetVerticalAlignment(VAlign_Center);
	Place(StatusFit, 80, 716, 560, 70);
	HostButton->OnClicked.AddDynamic(this, &ThisClass::Host);
	FindButton->OnClicked.AddDynamic(this, &ThisClass::Find);
	QuitButton->OnClicked.AddDynamic(this, &ThisClass::AskQuit);
	HelpButton->OnClicked.AddDynamic(this, &ThisClass::Help);
	OptionsButton->OnClicked.AddDynamic(this, &ThisClass::OpenOptions);
	TitleContent = Scale;
	auto NewPopup = [&](float Width = 1280, float Height = 800, FLinearColor Background = TBPaper::Ink.CopyWithNewOpacity(.62f))
	{
		auto* Overlay = WidgetTree->ConstructWidget<UCanvasPanel>();
		Fill(Overlay);
		auto FillPopup = [&](UWidget* Widget)
		{
			auto* Slot = Overlay->AddChildToCanvas(Widget);
			Slot->SetAnchors(FAnchors(0, 0, 1, 1));
			Slot->SetOffsets(FMargin(0));
		};
		auto* Dim = WidgetTree->ConstructWidget<UImage>();
		Dim->SetColorAndOpacity(Background);
		FillPopup(Dim);
		auto* PopupScale = WidgetTree->ConstructWidget<UScaleBox>();
		PopupScale->SetStretch(EStretch::ScaleToFit);
		FillPopup(PopupScale);
		auto* PopupSize = WidgetTree->ConstructWidget<USizeBox>();
		PopupSize->SetWidthOverride(Width);
		PopupSize->SetHeightOverride(Height);
		PopupScale->SetContent(PopupSize);
		Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		PopupSize->SetContent(Canvas);
		return Overlay;
	};
	auto Face = [&](const FSlateBrush& Brush, float X, float Y, float W, float H)
	{
		auto* Panel = WidgetTree->ConstructWidget<UBorder>();
		Panel->SetBrush(Brush);
		Panel->SetVisibility(ESlateVisibility::HitTestInvisible);
		Place(Panel, X, Y, W, H);
		return Panel;
	};
	auto DialogButton = [&](const TCHAR* Name, const TCHAR* Key, float X, float Y, float W, FLinearColor Color)
	{
		auto* Button = AddButton(Name, TBText::Get(Key), X, Y, W);
		Button->SetStyle(TBPaper::PrintButtonStyle(Color));
		CastChecked<UTextBlock>(Button->GetContent())->SetFont(FSlateFontInfo(LogoFont, 13));
		auto* Slot = CastChecked<UButtonSlot>(Button->GetContent()->Slot);
		Slot->SetHorizontalAlignment(HAlign_Center);
		Slot->SetVerticalAlignment(VAlign_Center);
		return Button;
	};
	FinderOverlay = NewPopup(1280, 720, TBPaper::PrintInk.CopyWithNewOpacity(.63f));
	Face(FSlateRoundedBoxBrush(TBPaper::PrintInk, 0.f), 427, 227, 430, 282);
	Face(FSlateRoundedBoxBrush(TBPaper::PrintCream, 1.f, TBPaper::PrintInk, 2.f), 424, 223, 430, 282);
	Face(FSlateRoundedBoxBrush(TBPaper::PrintHoney, 1.f, TBPaper::PrintInk, 2.f), 450, 248, 195, 45)->SetRenderTransformAngle(-1.f);
	auto* FindCaption = Label(TBText::Get(TEXT("Root.Title.Find")), 18, TBPaper::PrintInk, true);
	FindCaption->SetJustification(ETextJustify::Center);
	Place(FindCaption, 451, 249, 192, 43);
	RoomHintText = Label(FText::GetEmpty(), 13, TBPaper::PrintInk);
	RoomHintText->SetJustification(ETextJustify::Center);
	Place(RoomHintText, 447, 352, 385, 56);
	RoomList = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("Rooms"));
	RoomList->SetScrollbarThickness(FVector2D(5, 5));
	Place(RoomList, 446, 304, 385, 123);
	BackFromFinderButton = DialogButton(TEXT("BackFromFinder"), TEXT("Root.Common.Back"), 450, 437, 105, TBPaper::PrintCream);
	RefreshRoomsButton = DialogButton(TEXT("RefreshRooms"), TEXT("Root.Title.Refresh"), 573, 437, 110, TBPaper::PrintHoney);
	JoinButton = DialogButton(TEXT("Join"), TEXT("Root.Title.Join"), 697, 437, 132, TBPaper::PrintAqua);
	BackFromFinderButton->OnClicked.AddDynamic(this, &ThisClass::CloseFinder);
	RefreshRoomsButton->OnClicked.AddDynamic(this, &ThisClass::Find);
	JoinButton->OnClicked.AddDynamic(this, &ThisClass::Join);
	SetRoomCardsShown(false);

	// 終了の確認。見た目と配置は WBP_TitleMenu の QuitOverlay が持つ。ここは文字と操作を結ぶだけ。
	QuitPrompt->SetText(TBText::Get(TEXT("Root.Title.ConfirmQuit")));
	QuitBackButton->SetCaption(TBText::Get(TEXT("Root.Common.Back")));
	QuitEndButton->SetCaption(TBText::Get(TEXT("Root.Title.QuitShort")));
	CancelQuitButton = QuitBackButton->GetButton();
	CancelQuitButton->OnHovered.AddDynamic(this, &ThisClass::Hover);
	CancelQuitButton->OnClicked.AddDynamic(this, &ThisClass::CancelQuit);
	QuitEndButton->GetButton()->OnHovered.AddDynamic(this, &ThisClass::Hover);
	QuitEndButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::Quit);

	// 遊び方。見た目と配置は WBP_TitleMenu の HelpOverlay が持つ。ここは文字と操作を結ぶだけ。
	HelpHeading->SetText(TBText::Get(TEXT("Root.Title.Help")));
	HelpToyTab->SetCaption(TBText::Get(TEXT("Root.Help.ToyTab")));
	HelpHumanTab->SetCaption(TBText::Get(TEXT("Root.Help.HumanTab")));
	HelpCloseButton->SetCaption(TBText::Get(TEXT("Root.Help.Close")));
	HelpToyButton = HelpToyTab->GetButton();
	HelpHumanButton = HelpHumanTab->GetButton();
	HelpBadges = {HelpBadge1, HelpBadge2, HelpBadge3};
	HelpSpeech = {HelpSpeech1, HelpSpeech2, HelpSpeech3};
	for (int32 Index = 0; Index < HelpBadges.Num(); ++Index)
	{
		HelpBadges[Index]->SetNumber(Index + 1);
	}
	for (UButton* Button : {HelpToyButton.Get(), HelpHumanButton.Get(), HelpCloseButton->GetButton()})
	{
		Button->OnHovered.AddDynamic(this, &ThisClass::Hover);
	}
	HelpToyButton->OnClicked.AddDynamic(this, &ThisClass::ShowToyHelp);
	HelpHumanButton->OnClicked.AddDynamic(this, &ThisClass::ShowHumanHelp);
	HelpCloseButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::CloseHelp);
	return true;
}

void UTBTitleMenu::AskQuit()
{
	TitleContent->SetIsEnabled(false);
	QuitOverlay->SetVisibility(ESlateVisibility::Visible);
	CancelQuitButton->SetKeyboardFocus();
}

void UTBTitleMenu::CancelQuit()
{
	QuitOverlay->SetVisibility(ESlateVisibility::Collapsed);
	TitleContent->SetIsEnabled(true);
	QuitButton->SetKeyboardFocus();
}

void UTBTitleMenu::Quit()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void UTBTitleMenu::RefreshHelpText()
{
	// 選ばれたタブの見た目は WBP の層が持つ。ここでは出し入れだけ。
	HelpToyTab->SetSelected(!bHumanHelp);
	HelpHumanTab->SetSelected(bHumanHelp);
	HelpGoal->SetText(TBText::Get(bHumanHelp ? TEXT("Root.Help.HumanGoal") : TEXT("Root.Help.ToyGoal")));
	const TCHAR* Role = bHumanHelp ? TEXT("Human") : TEXT("Toy");
	for (int32 Index = 0; Index < HelpBadges.Num(); ++Index)
	{
		const FString Prefix = FString::Printf(TEXT("Root.Help.%s.Panel%d."), Role, Index + 1);
		HelpBadges[Index]->SetCaption(TBText::Get(*(Prefix + TEXT("Caption"))));
		HelpSpeech[Index]->SetText(TBText::Get(*(Prefix + TEXT("Speech"))));
	}
	HelpComic->SetBrushFromTexture(TBPaper::Art(bHumanHelp ? TEXT("GuideHuman") : TEXT("GuideToy")));
}

void UTBTitleMenu::ShowToyHelp()
{
	bHumanHelp = false;
	RefreshHelpText();
	HelpToyButton->SetKeyboardFocus();
}

void UTBTitleMenu::ShowHumanHelp()
{
	bHumanHelp = true;
	RefreshHelpText();
	HelpHumanButton->SetKeyboardFocus();
}

void UTBTitleMenu::Help()
{
	TitleContent->SetVisibility(ESlateVisibility::Collapsed);
	HelpOverlay->SetVisibility(ESlateVisibility::Visible);
	ShowToyHelp();
}

void UTBTitleMenu::CloseHelp()
{
	HelpOverlay->SetVisibility(ESlateVisibility::Collapsed);
	TitleContent->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	HelpButton->SetKeyboardFocus();
}

FReply UTBTitleMenu::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	if (!bLayoutReady) return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);
	if (UTBLoadingScreenSubsystem::IsCovering(GetGameInstance())) return FReply::Handled();
	// 音量・再生などのメディアキーは UE のキーにない（無効なキーで届く）。これでは飛ばさない。
	if (State == EState::Story && KeyEvent.GetKey().IsValid())
	{
		SkipStory();
		return FReply::Handled();
	}
	NoteInput();
	const FKey Key = KeyEvent.GetKey();
	const bool bBack = Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right;
	if (HelpOverlay && HelpOverlay->GetVisibility() == ESlateVisibility::Visible)
	{
		if (bBack)
		{
			CloseHelp();
			return FReply::Handled();
		}
		if (HelpToyButton->HasKeyboardFocus() || HelpHumanButton->HasKeyboardFocus())
		{
			if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left) { ShowToyHelp(); return FReply::Handled(); }
			if (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right) { ShowHumanHelp(); return FReply::Handled(); }
		}
	}
	if (QuitOverlay->GetVisibility() == ESlateVisibility::Visible && bBack)
	{
		CancelQuit();
		return FReply::Handled();
	}
	if (bRoomCardsShown && bBack)
	{
		CloseFinder();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);
}
