// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"

// 枠と文字を別々に中央揃えする。文字幅や行の高さが変わっても円を引き伸ばさない。
struct FTBKeyCap
{
	void Set(UTextBlock* Text, const FString& Key, bool bGamepad, bool bMovement = false)
	{
		Text->SetText(FText::FromString(Key));
		const bool bSingle = bGamepad && Key.Len() == 1;
		const bool bCircle = bSingle && FCString::Strchr(TEXT("ABXY×○□△+−"), Key[0]);
		const bool bCross = bSingle && FCString::Strchr(TEXT("↑↓←→"), Key[0]);
		const bool bStick = bGamepad && (bMovement || Key == TEXT("RS") || Key == TEXT("LSB") ||
		    Key == TEXT("RSB") || Key == TEXT("L3") || Key == TEXT("R3"));
		if (!Cap.IsValid())
		{
			Cap = Cast<UBorder>(Text->GetParent());
			if (!Cap.IsValid()) return;
			Rounding = Cap->Background.OutlineSettings.RoundingType;
		}
		FSlateBrush Brush = Cap->Background;
		Brush.OutlineSettings.RoundingType = bStick ? ESlateBrushRoundingType::HalfHeightRadius : Rounding;
		Cap->SetBrush(Brush);
		const bool bIcon = bCircle || bCross;
		if (!Face.IsValid())
		{
			if (!bIcon) return;
			Wrap(Text);
		}

		Cap->SetBrushColor(bIcon ? FLinearColor::Transparent : Tint);
		Cap->SetPadding(bIcon ? FMargin(0.f) : Padding);
		Face->SetVisibility(bIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		Arm->SetVisibility(bCross ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (!bIcon) return;
		const float Side = FMath::RoundToFloat(Text->GetFont().Size * 2.15f);
		const float Bar = FMath::RoundToFloat(Side * .46f);
		Brush.OutlineSettings.RoundingType = bCircle ? ESlateBrushRoundingType::HalfHeightRadius : ESlateBrushRoundingType::FixedRadius;
		Brush.SetImageSize(FVector2f(bCross ? Bar : Side, Side));
		Face->SetBrush(Brush);
		if (bCross)
		{
			Brush.SetImageSize(FVector2f(Side, Bar));
			Arm->SetBrush(Brush);
		}
	}

private:
	// 円・十字を初めて使うときだけ WBP の札の内側に重ねる。十字は縦棒と横棒で描く。
	void Wrap(UTextBlock* Text)
	{
		Padding = Cap->GetPadding();
		Tint = Cap->GetBrushColor();
		auto* Layers = NewObject<UOverlay>(Cap.Get());
		Face = NewObject<UImage>(Layers);
		Arm = NewObject<UImage>(Layers);
		Face->SetColorAndOpacity(Tint);
		Arm->SetColorAndOpacity(Tint);
		UWidget* Items[] = {Face.Get(), Arm.Get(), Text};
		for (UWidget* Item : Items)
		{
			auto* Layer = Layers->AddChildToOverlay(Item);
			Layer->SetHorizontalAlignment(HAlign_Center);
			Layer->SetVerticalAlignment(VAlign_Center);
		}
		Cap->SetContent(Layers);
	}

	TWeakObjectPtr<UBorder> Cap;
	TWeakObjectPtr<UImage> Face, Arm;
	ESlateBrushRoundingType::Type Rounding = ESlateBrushRoundingType::FixedRadius;
	FMargin Padding;
	FLinearColor Tint;
};
