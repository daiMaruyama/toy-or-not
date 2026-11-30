// Copyright (c) 2026 Mamodou. All Rights Reserved.

#include "UI/TBHudMatchCues.h"
#include "ToonStory.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "UI/TBUIText.h"

namespace
{
	void SetShown(UWidget* Widget, bool bShown)
	{
		const ESlateVisibility Wanted = bShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		if (Widget->GetVisibility() != Wanted) Widget->SetVisibility(Wanted);
	}

	// 文字が空なら札ごと隠す。
	void SetLabel(UWidget* Panel, UTextBlock* Text, FString& Shown, const FString& Value)
	{
		SetShown(Panel, !Value.IsEmpty());
		if (Shown == Value) return;
		Shown = Value;
		if (!Value.IsEmpty()) Text->SetText(FText::FromString(Value));
	}

	void SetProgress(UProgressBar* Bar, float& Shown, float Value)
	{
		Value = FMath::Clamp(Value, 0.f, 1.f);
		if (Shown == Value) return;
		Shown = Value;
		Bar->SetPercent(Value);
	}
}

UTBHudMatchCues* UTBHudMatchCues::Create(APlayerController* Owner)
{
	const TCHAR* Path = TEXT("/Game/UI/Designer/WBP_HudMatchCues.WBP_HudMatchCues_C");
	UClass* WidgetClass = Owner ? LoadClass<UTBHudMatchCues>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn) : nullptr;
	if (Owner && !WidgetClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s が読めないので、試合中の下と真ん中の札を出さない"), Path);
	}
	return WidgetClass ? CreateWidget<UTBHudMatchCues>(Owner, WidgetClass) : nullptr;
}

void UTBHudMatchCues::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = HideBanner && HideBannerText && MomBanner && MomBannerText && RescuePanel && RescueText && RescueBar &&
	    PersuadePanel && PersuadeText && PersuadeBar && PersuadePauseText && ActionPanel && ActionText && ActionBar &&
	    StuckText && NoticePanel && NoticeText;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_HudMatchCues に、BindWidget の部品が足りないので、試合中の下と真ん中の札を出さない"));
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	PersuadePauseText->SetText(TBText::Get(TEXT("Canvas.PersuadePause")));
	StuckText->SetText(TBText::Get(TEXT("Canvas.StuckHelp")));
	// 進み具合は、最初の Show で必ず入れ直す。
	Shown.RescueProgress = Shown.PersuadeProgress = Shown.ActionProgress = -1;
	SetVisibility(ESlateVisibility::Collapsed);
}

void UTBHudMatchCues::Show(const FTBHudCues& Cues)
{
	if (!bLayoutReady) return;
	SetShown(this, true);
	SetLabel(HideBanner, HideBannerText, Shown.HideBanner, Cues.HideBanner);
	SetLabel(MomBanner, MomBannerText, Shown.MomBanner, Cues.MomBanner);
	SetLabel(RescuePanel, RescueText, Shown.Rescue, Cues.Rescue);
	SetProgress(RescueBar, Shown.RescueProgress, Cues.RescueProgress);
	SetLabel(PersuadePanel, PersuadeText, Shown.Persuade, Cues.Persuade);
	SetProgress(PersuadeBar, Shown.PersuadeProgress, Cues.PersuadeProgress);
	SetLabel(ActionPanel, ActionText, Shown.Action, Cues.Action);
	SetProgress(ActionBar, Shown.ActionProgress, Cues.ActionProgress);
	SetShown(StuckText, Cues.bStuckHint);
	SetLabel(NoticePanel, NoticeText, Shown.Notice, Cues.Notice);
}

void UTBHudMatchCues::Hide()
{
	SetShown(this, false);
}
