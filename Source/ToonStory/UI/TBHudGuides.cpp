// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudGuides.h"
#include "ToonStory.h"
#include "GameFramework/PlayerController.h"

UTBHudGuides* UTBHudGuides::Create(APlayerController* Owner)
{
	const TCHAR* Path = TEXT("/Game/UI/Designer/WBP_HudGuides.WBP_HudGuides_C");
	UClass* WidgetClass = Owner ? LoadClass<UTBHudGuides>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn) : nullptr;
	if (Owner && !WidgetClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s が読めないので、案内札を出さない"), Path);
	}
	return WidgetClass ? CreateWidget<UTBHudGuides>(Owner, WidgetClass) : nullptr;
}

void UTBHudGuides::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = MomCue && BoxCue && ExitCue;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_HudGuides に、BindWidget の部品が足りないので、案内札を出さない"));
	}
	SetVisibility(ESlateVisibility::Collapsed);
}

void UTBHudGuides::Show(const FTBHudGuideLayout* Mom, const FTBHudGuideLayout* Box, const FTBHudGuideLayout* Exit, float U, float S,
    float ToLocal)
{
	if (!bLayoutReady) return;
	if (GetVisibility() != ESlateVisibility::HitTestInvisible) SetVisibility(ESlateVisibility::HitTestInvisible);
	const TPair<UTBHudGuideCue*, const FTBHudGuideLayout*> Cues[] = {{MomCue, Mom}, {BoxCue, Box}, {ExitCue, Exit}};
	for (const auto& [Cue, Layout] : Cues)
	{
		if (Layout) Cue->Show(*Layout, U, S, ToLocal);
		else Cue->Hide();
	}
}

void UTBHudGuides::Hide()
{
	if (GetVisibility() != ESlateVisibility::Collapsed) SetVisibility(ESlateVisibility::Collapsed);
}
