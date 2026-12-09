// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudBlackout.h"
#include "ToonStory.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"

namespace
{
	void SetBlackoutShown(UWidget* Widget, bool bShown)
	{
		const ESlateVisibility Wanted = bShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		if (Widget->GetVisibility() != Wanted) Widget->SetVisibility(Wanted);
	}

	void SetBlackoutLabel(UTextBlock* Text, FString& Shown, const FString& Value)
	{
		if (Shown == Value) return;
		Shown = Value;
		Text->SetText(FText::FromString(Value));
	}
}

UTBHudBlackout* UTBHudBlackout::Create(APlayerController* Owner)
{
	const TCHAR* Path = TEXT("/Game/UI/Designer/WBP_HudBlackout.WBP_HudBlackout_C");
	UClass* WidgetClass = Owner ? LoadClass<UTBHudBlackout>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn) : nullptr;
	if (Owner && !WidgetClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s が読めないので、全画面の黒を出さない"), Path);
	}
	return WidgetClass ? CreateWidget<UTBHudBlackout>(Owner, WidgetClass) : nullptr;
}

void UTBHudBlackout::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = FullBlack && Letterbox && WaitText && EntrancePanel && EntranceText;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_HudBlackout に、BindWidget の部品が足りないので、全画面の黒を出さない"));
	}
	SetVisibility(ESlateVisibility::Collapsed);
}

void UTBHudBlackout::SetFade(float Fade)
{
	SetBlackoutShown(FullBlack, Fade > 0.f);
	if (ShownFade == Fade) return;
	ShownFade = Fade;
	FullBlack->SetRenderOpacity(Fade);
}

void UTBHudBlackout::ShowPreparation(bool bEntrance, const FString& Text)
{
	if (!bLayoutReady) return;
	SetBlackoutShown(this, true);
	SetBlackoutShown(Letterbox, false);
	SetFade(bEntrance ? 0.f : 1.f);
	SetBlackoutShown(WaitText, !bEntrance);
	SetBlackoutShown(EntrancePanel, bEntrance);
	SetBlackoutLabel(bEntrance ? EntranceText : WaitText, bEntrance ? ShownEntrance : ShownWait, Text);
}

void UTBHudBlackout::ShowIgnition(float Fade)
{
	if (!bLayoutReady) return;
	SetBlackoutShown(this, true);
	SetBlackoutShown(Letterbox, true);
	SetFade(Fade);
	SetBlackoutShown(WaitText, false);
	SetBlackoutShown(EntrancePanel, false);
}

void UTBHudBlackout::Hide()
{
	SetBlackoutShown(this, false);
}
