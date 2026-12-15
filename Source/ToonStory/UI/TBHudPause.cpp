// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudPause.h"
#include "ToonStory.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "UI/TBHUD.h"
#include "Input/TBKeyLabels.h"
#include "UI/TBHudPauseCard.h"
#include "UI/TBTitleChoice.h"
#include "UI/TBUIText.h"

UTBHudPause* UTBHudPause::Create(APlayerController* Owner)
{
	const TCHAR* Path = TEXT("/Game/UI/Designer/WBP_HudPause.WBP_HudPause_C");
	UClass* WidgetClass = Owner ? LoadClass<UTBHudPause>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn) : nullptr;
	if (Owner && !WidgetClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s が読めないので、ポーズの画面を出さない"), Path);
	}
	return WidgetClass ? CreateWidget<UTBHudPause>(Owner, WidgetClass) : nullptr;
}

void UTBHudPause::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = TitleText && NoteText && ResetCard && ResumeCard && PlayersCard && OptionsButton && LeaveButton;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_HudPause に、BindWidget の部品が足りないので、ポーズの画面を出さない"));
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	// 文字は言語に追従する文字（TBText::Get）なので、作ったときに 1 回入れるだけでよい。
	TitleText->SetText(TBText::Get(TEXT("Canvas.PauseTitle")));
	NoteText->SetText(TBText::Get(TEXT("Canvas.OnlineContinues")));
	ResetCard->SetCaption(TBText::Get(TEXT("Canvas.ResetPosition")));
	ResumeCard->SetCaption(TBText::Get(TEXT("Canvas.Resume")));
	PlayersCard->SetCaption(TBText::Get(TEXT("Canvas.PausePlayers")));
	OptionsButton->SetCaption(TBText::Get(TEXT("Stage.Options")));
	LeaveButton->SetCaption(TBText::Get(TEXT("Stage.Leave")));
	ResetCard->GetButton()->OnClicked.AddDynamic(this, &ThisClass::ResetClicked);
	ResumeCard->GetButton()->OnClicked.AddDynamic(this, &ThisClass::ResumeClicked);
	PlayersCard->GetButton()->OnClicked.AddDynamic(this, &ThisClass::PlayersClicked);
	OptionsButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::OptionsClicked);
	LeaveButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::LeaveClicked);
	ResetCard->GetButton()->OnHovered.AddDynamic(this, &ThisClass::ResetHovered);
	ResumeCard->GetButton()->OnHovered.AddDynamic(this, &ThisClass::ResumeHovered);
	PlayersCard->GetButton()->OnHovered.AddDynamic(this, &ThisClass::PlayersHovered);
	OptionsButton->GetButton()->OnHovered.AddDynamic(this, &ThisClass::OptionsHovered);
	LeaveButton->GetButton()->OnHovered.AddDynamic(this, &ThisClass::LeaveHovered);
	SetVisibility(ESlateVisibility::Collapsed);
}

void UTBHudPause::Show(ATBHUD* InOwner)
{
	if (!bLayoutReady) return;
	Owner = InOwner;
	if (auto* Card = Cast<UTBHudPauseCard>(ResumeCard))
		Card->UpdateKeyHint(TB::UsingGamepad() ? TB::FormatKey(EKeys::Gamepad_FaceButton_Right) : FString());
	if (GetVisibility() != ESlateVisibility::SelfHitTestInvisible) SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UTBHudPause::Hide()
{
	if (GetVisibility() != ESlateVisibility::Collapsed) SetVisibility(ESlateVisibility::Collapsed);
}

void UTBHudPause::Press(FName Id)
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxClick(Id);
}

void UTBHudPause::Hover(FName Id)
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxBeginCursorOver(Id);
}

void UTBHudPause::ResetClicked() { Press(TEXT("Unstuck")); }
void UTBHudPause::ResumeClicked() { Press(TEXT("Resume")); }
void UTBHudPause::PlayersClicked() { Press(TEXT("Players")); }
void UTBHudPause::OptionsClicked() { Press(TEXT("OpenOptions")); }
void UTBHudPause::LeaveClicked() { Press(TEXT("Leave")); }
void UTBHudPause::ResetHovered() { Hover(TEXT("Unstuck")); }
void UTBHudPause::ResumeHovered() { Hover(TEXT("Resume")); }
void UTBHudPause::PlayersHovered() { Hover(TEXT("Players")); }
void UTBHudPause::OptionsHovered() { Hover(TEXT("OpenOptions")); }
void UTBHudPause::LeaveHovered() { Hover(TEXT("Leave")); }
