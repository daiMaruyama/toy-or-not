// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudGuideCue.h"
#include "ToonStory.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"

namespace
{
	void SetGuideShown(UWidget* Widget, bool bShown)
	{
		const ESlateVisibility Wanted = bShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		if (Widget->GetVisibility() != Wanted) Widget->SetVisibility(Wanted);
	}

	// Canvas の上の部品を、位置と大きさで置く（基準点と回転の中心は WBP が持つ）。
	void PlaceGuide(UWidget* Widget, FVector2D Position, FVector2D Size)
	{
		if (auto* Slot = Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			Slot->SetPosition(Position);
			Slot->SetSize(Size);
		}
	}
}

void UTBHudGuideCue::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = Connector && EdgeArrow && PinOuter && PinInner && Panel && PanelScale && CenterShade && EdgeShade && LeftArrow &&
	    RightArrow && LeftGap && RightGap && LabelDrop && LabelText && DetailText;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s に、BindWidget の部品が足りないので、案内札を出さない"), *GetClass()->GetName());
	}
	SetVisibility(ESlateVisibility::Collapsed);
}

void UTBHudGuideCue::Show(const FTBHudGuideLayout& Layout, float U, float S, float ToLocal)
{
	if (!bLayoutReady) return;
	SetGuideShown(this, true);
	// つなぐ線：ピンから札の端まで。線の画像は上下をぼかしてあるので、8 段のうち 4.5 段ぶんが線の太さになる。
	SetGuideShown(Connector, Layout.bAnchored);
	if (Layout.bAnchored)
	{
		const FVector2D Along = Layout.Join - Layout.Pin;
		PlaceGuide(Connector, Layout.Pin * ToLocal, FVector2D(Along.Size(), 1.4f * S * 8 / 4.5f) * ToLocal);
		Connector->SetRenderTransformAngle(FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X)));
	}
	// ピン、または画面の上下の端を指す矢印。
	const bool bPin = Layout.bAnchored && !Layout.bVerticalEdge;
	const bool bEdge = Layout.bAnchored && Layout.bVerticalEdge;
	SetGuideShown(PinOuter, bPin);
	SetGuideShown(PinInner, bPin);
	SetGuideShown(EdgeArrow, bEdge);
	if (bPin)
	{
		PlaceGuide(PinOuter, Layout.Pin * ToLocal, FVector2D(8 * S) * ToLocal);
		PlaceGuide(PinInner, Layout.Pin * ToLocal, FVector2D(4.6f * S) * ToLocal);
	}
	if (bEdge)
	{
		// 矢印の画像は下向きで、ピンから見て横 -7.5〜7.5、縦 -3.5〜6（単位は S）。上向きは上下を返す。
		const float Top = Layout.EdgeSign > 0 ? -3.5f : -6.f;
		PlaceGuide(EdgeArrow, (Layout.Pin + FVector2D(-7.5f, Top) * S) * ToLocal, FVector2D(15, 9.5f) * S * ToLocal);
		EdgeArrow->SetRenderScale(FVector2D(1, Layout.EdgeSign > 0 ? 1 : -1));
	}
	// 札は U が 1 のときの大きさで作ってあるので、置いてから U 倍にする。
	if (auto* PanelSlot = Cast<UCanvasPanelSlot>(PanelScale->Slot)) PanelSlot->SetPosition(Layout.Panel * ToLocal);
	PanelScale->SetUserSpecifiedScale(U * ToLocal);
	Panel->SetWidthOverride(Layout.Size.X / U);
	Panel->SetHeightOverride(Layout.Size.Y / U);
	SetGuideShown(CenterShade, Layout.bAnchored);
	SetGuideShown(EdgeShade, !Layout.bAnchored);
	SetGuideShown(LeftArrow, Layout.bArrowLeft);
	SetGuideShown(LeftGap, Layout.bArrowLeft);
	SetGuideShown(RightArrow, Layout.bArrowRight);
	SetGuideShown(RightGap, Layout.bArrowRight);
	SetGuideShown(LabelDrop, Layout.Detail.IsEmpty());
	SetGuideShown(DetailText, !Layout.Detail.IsEmpty());
	if (ShownLabel != Layout.Label)
	{
		ShownLabel = Layout.Label;
		LabelText->SetText(FText::FromString(Layout.Label));
	}
	if (ShownDetail != Layout.Detail)
	{
		ShownDetail = Layout.Detail;
		DetailText->SetText(FText::FromString(Layout.Detail));
	}
}

void UTBHudGuideCue::Hide()
{
	SetGuideShown(this, false);
}
