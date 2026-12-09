// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudResults.h"
#include "ToonStory.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "UI/TBHUD.h"
#include "UI/TBTitleChoice.h"
#include "UI/TBUIText.h"

UTBHudResults* UTBHudResults::Create(APlayerController* Owner)
{
	const TCHAR* Path = TEXT("/Game/UI/Designer/WBP_HudResults.WBP_HudResults_C");
	UClass* WidgetClass = Owner ? LoadClass<UTBHudResults>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn) : nullptr;
	if (Owner && !WidgetClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s が読めないので、結果の画面を出さない"), Path);
	}
	return WidgetClass ? CreateWidget<UTBHudResults>(Owner, WidgetClass) : nullptr;
}

void UTBHudResults::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = LookTeal && LookGold && LookPaper && LookTall && Crown && TitleText && StatusText && ErrorText &&
	    ErrorStatusText && RetryButton && SpectateSingle && SpectateMany && SpectateLineSingle && SpectateLineMany && SpectateHint;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_HudResults に、BindWidget の部品が足りないので、結果の画面を出さない"));
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	RetryButton->SetCaption(TBText::Get(TEXT("Canvas.RetryLobby")));
	RetryButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::RetryClicked);
	RetryButton->GetButton()->OnHovered.AddDynamic(this, &ThisClass::RetryHovered);
	SetVisibility(ESlateVisibility::Collapsed);
}

void UTBHudResults::Show(ATBHUD* InOwner, const FTBHudResultView& View)
{
	if (!bLayoutReady) return;
	Owner = InOwner;
	if (!bHasShown || !(View == ShownView))
	{
		bHasShown = true;
		ShownView = View;
		auto Show = [](UWidget* Widget, bool bShown)
		{
			Widget->SetVisibility(bShown ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		};
		using ELook = FTBHudResultView::ELook;
		// 看板の見た目は、エラーのときだけ高い看板（色は紙）。それ以外は 3 色から選ぶ。
		Show(LookTeal, !View.bError && View.Look == ELook::Teal);
		Show(LookGold, !View.bError && View.Look == ELook::Gold);
		Show(LookPaper, !View.bError && View.Look == ELook::Paper);
		Show(LookTall, View.bError);
		Show(Crown, View.bCrown);
		TitleText->SetText(FText::FromString(View.Title));
		Show(StatusText, !View.bError);
		StatusText->SetText(FText::FromString(View.Status));
		Show(ErrorText, View.bError);
		ErrorText->SetText(FText::FromString(View.ErrorText));
		Show(ErrorStatusText, View.bError && !View.bRetry);
		ErrorStatusText->SetText(FText::FromString(View.Status));
		RetryButton->SetVisibility(View.bError && View.bRetry ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		Show(SpectateSingle, View.bSpectate && !View.bSpectateMany);
		Show(SpectateMany, View.bSpectate && View.bSpectateMany);
		SpectateLineSingle->SetText(FText::FromString(View.SpectateLine));
		SpectateLineMany->SetText(FText::FromString(View.SpectateLine));
		SpectateHint->SetText(FText::FromString(View.SpectateHint));
	}
	if (GetVisibility() != ESlateVisibility::SelfHitTestInvisible) SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UTBHudResults::Hide()
{
	if (GetVisibility() != ESlateVisibility::Collapsed) SetVisibility(ESlateVisibility::Collapsed);
	// 次に出すときは、必ず入れ直す。
	bHasShown = false;
}

void UTBHudResults::RetryClicked()
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxClick(TEXT("RetryLobbyReturn"));
}

void UTBHudResults::RetryHovered()
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxBeginCursorOver(TEXT("RetryLobbyReturn"));
}
