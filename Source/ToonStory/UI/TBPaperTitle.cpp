// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBUIText.h"
#include "UI/TBTitleMenu.h"
#include "UI/TBPaperButtonWidget.h"
#include "UI/TBHelpBadge.h"
#include "UI/TBRoomRow.h"
#include "UI/TBTitleChoice.h"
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
	const bool bBodyReady = TitleScale && TitlePrintSheet && HostButton && FindButton && HelpButton && OptionsButton && QuitButton &&
	    LogoImage && StatusText && Blackout;
	const bool bQuitReady = MenuLayer && QuitOverlay && QuitPrompt && QuitBackButton && QuitEndButton;
	const bool bHelpReady = HelpOverlay && HelpComic && HelpHeading && HelpGoal && HelpToyTab && HelpHumanTab && HelpCloseButton &&
	    HelpBadge1 && HelpBadge2 && HelpBadge3 && HelpSpeech1 && HelpSpeech2 && HelpSpeech3;
	const bool bFinderReady = FinderOverlay && FinderHeading && FinderRoomsLayout && FinderEmptyLayout && RoomList && RoomHintText &&
	    RoomEmptyHintText && FinderBack && FinderRefresh && FinderJoin && FinderBackEmpty && FinderRefreshEmpty;
	if (!bBodyReady || !bQuitReady || !bHelpReady || !bFinderReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_TitleMenu に、BindWidget の部品（タイトルの本体・終了の確認・遊び方・部屋の一覧）が足りないので、タイトルの画面を作らない"));
		return false;
	}
	// タイトルの本体。見た目と配置は WBP が持つ。ここは文字と操作を結ぶだけ。
	// 文字は言語に追従する文字（TBText::Get）なので、作ったときに 1 回入れるだけでよい。
	HostButton->SetCaption(TBText::Get(TEXT("Root.Title.Host")));
	FindButton->SetCaption(TBText::Get(TEXT("Root.Title.Find")));
	HelpButton->SetCaption(TBText::Get(TEXT("Root.Title.Help")));
	OptionsButton->SetCaption(TBText::Get(TEXT("Options.Title")));
	QuitButton->SetCaption(TBText::Get(TEXT("Root.Title.QuitShort")));
	HostButton->GetButton()->OnPressed.AddDynamic(this, &ThisClass::HostPressed);
	HostButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::Host);
	FindButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::Find);
	QuitButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::AskQuit);
	HelpButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::Help);
	OptionsButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::OpenOptions);
	for (UTBTitleChoice* Choice : {HostButton.Get(), FindButton.Get(), HelpButton.Get(), OptionsButton.Get(), QuitButton.Get()})
	{
		Choice->GetButton()->OnHovered.AddUniqueDynamic(this, &ThisClass::Hover);
	}
	TitleContent = TitleScale;
	// 部屋の一覧。見た目と配置は WBP_TitleMenu の FinderOverlay が持つ。ここは文字と操作を結ぶだけ。
	RoomRowClass = LoadClass<UTBRoomRow>(nullptr, TEXT("/Game/UI/Designer/Parts/WBP_RoomRow.WBP_RoomRow_C"), nullptr, LOAD_Quiet | LOAD_NoWarn);
	if (!RoomRowClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("/Game/UI/Designer/Parts/WBP_RoomRow が読めないので、タイトルの画面を作らない"));
		return false;
	}
	FinderHeading->SetText(TBText::Get(TEXT("Root.Title.Find")));
	FinderBack->SetCaption(TBText::Get(TEXT("Root.Common.Back")));
	FinderBackEmpty->SetCaption(TBText::Get(TEXT("Root.Common.Back")));
	FinderRefresh->SetCaption(TBText::Get(TEXT("Root.Title.Refresh")));
	FinderRefreshEmpty->SetCaption(TBText::Get(TEXT("Root.Title.Refresh")));
	FinderJoin->SetCaption(TBText::Get(TEXT("Root.Title.Join")));
	for (UTBPaperButton* Part : {FinderBack.Get(), FinderBackEmpty.Get(), FinderRefresh.Get(), FinderRefreshEmpty.Get(), FinderJoin.Get()})
	{
		Part->GetButton()->OnHovered.AddDynamic(this, &ThisClass::Hover);
	}
	FinderBack->GetButton()->OnClicked.AddDynamic(this, &ThisClass::CloseFinder);
	FinderBackEmpty->GetButton()->OnClicked.AddDynamic(this, &ThisClass::CloseFinder);
	FinderRefresh->GetButton()->OnClicked.AddDynamic(this, &ThisClass::Find);
	FinderRefreshEmpty->GetButton()->OnClicked.AddDynamic(this, &ThisClass::Find);
	FinderJoin->GetButton()->OnClicked.AddDynamic(this, &ThisClass::Join);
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
	QuitButton->GetButton()->SetKeyboardFocus();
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
	HelpButton->GetButton()->SetKeyboardFocus();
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
	if (bBack && !KeyEvent.IsRepeat() && Session && Session->CanCancelMigration())
	{
		Host();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);
}
