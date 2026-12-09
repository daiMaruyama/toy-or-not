// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudGazeShade.h"
#include "ToonStory.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "GameFramework/PlayerController.h"

UTBHudGazeShade* UTBHudGazeShade::Create(APlayerController* Owner)
{
	const TCHAR* Path = TEXT("/Game/UI/Designer/WBP_HudGazeShade.WBP_HudGazeShade_C");
	UClass* WidgetClass = Owner ? LoadClass<UTBHudGazeShade>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn) : nullptr;
	if (Owner && !WidgetClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s が読めないので、凝視の縁の影を出さない"), Path);
	}
	return WidgetClass ? CreateWidget<UTBHudGazeShade>(Owner, WidgetClass) : nullptr;
}

void UTBHudGazeShade::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = TopEdge && BottomEdge && LeftEdge && RightEdge;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_HudGazeShade に、4 辺の画像が足りないので、凝視の縁の影を出さない"));
	}
	SetVisibility(ESlateVisibility::Collapsed);
}

void UTBHudGazeShade::Show(FLinearColor Color, float Thickness, float Alpha)
{
	if (!bLayoutReady) return;
	if (GetVisibility() != ESlateVisibility::HitTestInvisible) SetVisibility(ESlateVisibility::HitTestInvisible);
	// 上下の辺は横いっぱいに伸ばして高さを、左右の辺は縦いっぱいに伸ばして幅を入れる。4 辺は角で重なって、角ほど濃くなる。
	const FMargin Across(0, 0, 0, Thickness), Down(0, 0, Thickness, 0);
	for (const TPair<UImage*, FMargin>& Edge : {TPair<UImage*, FMargin>(TopEdge, Across), TPair<UImage*, FMargin>(BottomEdge, Across),
	         TPair<UImage*, FMargin>(LeftEdge, Down), TPair<UImage*, FMargin>(RightEdge, Down)})
	{
		if (auto* EdgeSlot = Cast<UCanvasPanelSlot>(Edge.Key->Slot)) EdgeSlot->SetOffsets(Edge.Value);
		Edge.Key->SetColorAndOpacity(Color.CopyWithNewOpacity(Alpha));
	}
}

void UTBHudGazeShade::Hide()
{
	if (GetVisibility() != ESlateVisibility::Collapsed) SetVisibility(ESlateVisibility::Collapsed);
}
