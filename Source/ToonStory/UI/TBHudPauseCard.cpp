// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudPauseCard.h"
#include "ToonStory.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"

void UTBHudPauseCard::NativePreConstruct()
{
	Super::NativePreConstruct();
	Apply();
}

void UTBHudPauseCard::UpdateKeyHint(const FString& Override)
{
	if (!bShowKeyHint || Override == ShownKey) return;
	ShownKey = Override;
	Apply();
}

void UTBHudPauseCard::Apply()
{
	// 状態ごとの層の名前は、WBP の約束（Normal / Hover / Pressed / Disabled + 部品名）。
	const auto Find = [this](const FString& State, const TCHAR* Part) -> UWidget*
	{
		UWidget* Found = GetWidgetFromName(*(State + Part));
		if (!Found && !IsDesignTime())
		{
			UE_LOG(LogToonStory, Error, TEXT("WBP_HudPauseCard に %s%s が無い"), *State, Part);
		}
		return Found;
	};
	for (const TCHAR* State : {TEXT("Normal"), TEXT("Hover"), TEXT("Pressed"), TEXT("Disabled")})
	{
		const FString S(State);
		const bool bResting = S == TEXT("Normal") || S == TEXT("Disabled");
		if (auto* Image = Cast<UImage>(Find(S, TEXT("Icon"))))
		{
			if (Icon) Image->SetBrushFromTexture(Icon, false);
		}
		if (UWidget* Tape = Find(S, TEXT("TapeGroup"))) Tape->SetRenderTransformAngle(TapeTilt);
		if (UWidget* Badge = Find(S, TEXT("KeyHint")))
		{
			Badge->SetVisibility(bShowKeyHint ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
		if (auto* Text = Cast<UTextBlock>(Find(S, TEXT("KeyHintText")))) Text->SetText(ShownKey.IsEmpty() ? KeyHint : FText::FromString(ShownKey));
		if (!bResting) continue;
		if (UWidget* Back = Find(S, TEXT("BackGroup"))) Back->SetRenderTransformAngle(Tilt);
		if (UWidget* Layer = Find(S, TEXT("LayerGroup"))) Layer->SetRenderTransformAngle(Tilt);
		if (auto* CardFace = Cast<UBorder>(Find(S, TEXT("CardFace")))) CardFace->SetBrushColor(FaceColor);
	}
}
