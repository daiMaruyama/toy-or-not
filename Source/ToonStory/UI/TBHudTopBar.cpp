// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudTopBar.h"
#include "ToonStory.h"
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

	// bTotal なら「/ 5」の形にする。
	void SetNumber(UTextBlock* Text, int32& Shown, int32 Value, bool bTotal)
	{
		if (Shown == Value) return;
		Shown = Value;
		Text->SetText(FText::FromString(bTotal ? FString::Printf(TEXT("/ %d"), Value) : FString::FromInt(Value)));
	}
}

UTBHudTopBar* UTBHudTopBar::Create(APlayerController* Owner)
{
	const TCHAR* Path = TEXT("/Game/UI/Designer/WBP_HudTopBar.WBP_HudTopBar_C");
	UClass* WidgetClass = Owner ? LoadClass<UTBHudTopBar>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn) : nullptr;
	if (Owner && !WidgetClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s が読めないので、目標の札・時計・集計を出さない"), Path);
	}
	return WidgetClass ? CreateWidget<UTBHudTopBar>(Owner, WidgetClass) : nullptr;
}

void UTBHudTopBar::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = ToyTeamText && HumanTeamText && GoalText && ClockText && UrgentClockText && CollectedText &&
	    RequiredText && BoxedText && ToyTotalText && BoxEmptyIcon && BoxFullIcon;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_HudTopBar に、BindWidget の部品が足りないので、目標の札・時計・集計を出さない"));
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	ToyTeamText->SetText(TBText::Get(TEXT("Canvas.Toy")));
	HumanTeamText->SetText(TBText::Get(TEXT("Canvas.Human")));
	SetVisibility(ESlateVisibility::Collapsed);
}

void UTBHudTopBar::Show(bool bHuman, const TCHAR* Objective, int32 Seconds, int32 Collected, int32 Required, int32 Boxed, int32 ToyTotal)
{
	if (!bLayoutReady) return;
	SetShown(this, true);
	SetShown(ToyTeamText, !bHuman);
	SetShown(HumanTeamText, bHuman);
	if (ShownObjective != Objective)
	{
		ShownObjective = Objective;
		GoalText->SetText(TBText::Get(Objective));
	}
	if (ShownSeconds != Seconds)
	{
		ShownSeconds = Seconds;
		const FText Clock = FText::FromString(FString::Printf(TEXT("%02d:%02d"), Seconds / 60, Seconds % 60));
		ClockText->SetText(Clock);
		UrgentClockText->SetText(Clock);
		// 残り 10 秒からは、色の違う時計を出す。
		SetShown(ClockText, Seconds > 10);
		SetShown(UrgentClockText, Seconds <= 10);
	}
	SetNumber(CollectedText, ShownCollected, Collected, false);
	SetNumber(RequiredText, ShownRequired, Required, true);
	SetNumber(BoxedText, ShownBoxed, Boxed, false);
	SetNumber(ToyTotalText, ShownToyTotal, ToyTotal, true);
	SetShown(BoxEmptyIcon, Boxed <= 0);
	SetShown(BoxFullIcon, Boxed > 0);
}

void UTBHudTopBar::Hide()
{
	SetShown(this, false);
}
