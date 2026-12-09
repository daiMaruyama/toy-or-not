// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudConfirm.h"
#include "ToonStory.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "UI/TBHUD.h"
#include "UI/TBTitleChoice.h"
#include "UI/TBUIText.h"

UTBHudConfirm* UTBHudConfirm::Create(APlayerController* Owner)
{
	const TCHAR* Path = TEXT("/Game/UI/Designer/WBP_HudConfirm.WBP_HudConfirm_C");
	UClass* WidgetClass = Owner ? LoadClass<UTBHudConfirm>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn) : nullptr;
	if (Owner && !WidgetClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s が読めないので、確認のダイアログを出さない"), Path);
	}
	return WidgetClass ? CreateWidget<UTBHudConfirm>(Owner, WidgetClass) : nullptr;
}

void UTBHudConfirm::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = ShortLayout && TallLayout && QuestionShort && QuestionTall && DetailText && CancelShort && ConfirmShort &&
	    CancelTall && ConfirmTall;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_HudConfirm に、BindWidget の部品が足りないので、確認のダイアログを出さない"));
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	for (UTBTitleChoice* Cancel : {CancelShort.Get(), CancelTall.Get()})
	{
		Cancel->SetCaption(TBText::Get(TEXT("Root.Common.Back")));
		Cancel->GetButton()->OnClicked.AddDynamic(this, &ThisClass::CancelClicked);
		Cancel->GetButton()->OnHovered.AddDynamic(this, &ThisClass::CancelHovered);
	}
	for (UTBTitleChoice* Confirm : {ConfirmShort.Get(), ConfirmTall.Get()})
	{
		Confirm->GetButton()->OnClicked.AddDynamic(this, &ThisClass::ConfirmClicked);
		Confirm->GetButton()->OnHovered.AddDynamic(this, &ThisClass::ConfirmHovered);
	}
	SetVisibility(ESlateVisibility::Collapsed);
}

bool UTBHudConfirm::IsTall() const
{
	return !ShownDetail.IsEmpty();
}

UButton* UTBHudConfirm::GetCancelButton() const
{
	return bLayoutReady ? (IsTall() ? CancelTall : CancelShort)->GetButton() : nullptr;
}

UButton* UTBHudConfirm::GetConfirmButton() const
{
	return bLayoutReady ? (IsTall() ? ConfirmTall : ConfirmShort)->GetButton() : nullptr;
}

void UTBHudConfirm::Show(ATBHUD* InOwner, const FString& Question, const FString& Detail, FName InCancel, FName InConfirm,
    const FString& Action)
{
	if (!bLayoutReady) return;
	Owner = InOwner;
	CancelId = InCancel;
	ConfirmId = InConfirm;
	// 毎フレーム呼ばれるので、変わったときだけ文字を入れ直す。
	if (Question != ShownQuestion)
	{
		ShownQuestion = Question;
		QuestionShort->SetText(FText::FromString(Question));
		QuestionTall->SetText(FText::FromString(Question));
	}
	if (Detail != ShownDetail)
	{
		ShownDetail = Detail;
		DetailText->SetText(FText::FromString(Detail));
	}
	if (Action != ShownAction)
	{
		ShownAction = Action;
		ConfirmShort->SetCaption(FText::FromString(Action));
		ConfirmTall->SetCaption(FText::FromString(Action));
	}
	TallLayout->SetVisibility(IsTall() ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	ShortLayout->SetVisibility(IsTall() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	SetVisibility(ESlateVisibility::Visible);
}

void UTBHudConfirm::Hide()
{
	if (GetVisibility() != ESlateVisibility::Collapsed) SetVisibility(ESlateVisibility::Collapsed);
}

void UTBHudConfirm::CancelClicked()
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxClick(CancelId);
}

void UTBHudConfirm::ConfirmClicked()
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxClick(ConfirmId);
}

void UTBHudConfirm::CancelHovered()
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxBeginCursorOver(CancelId);
}

void UTBHudConfirm::ConfirmHovered()
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxBeginCursorOver(ConfirmId);
}
