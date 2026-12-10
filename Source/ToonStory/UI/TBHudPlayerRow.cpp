// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudPlayerRow.h"
#include "ToonStory.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "UI/TBHUD.h"
#include "UI/TBTitleChoice.h"
#include "UI/TBUIText.h"

void UTBHudPlayerRow::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = NameText && TagLayer && TagText && RemoveButton;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_HudPlayerRow に、BindWidget の部品が足りないので、参加者の行を出さない"));
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	RemoveButton->SetCaption(TBText::Get(TEXT("Root.Players.Remove")));
	RemoveButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::RemoveClicked);
	RemoveButton->GetButton()->OnHovered.AddDynamic(this, &ThisClass::RemoveHovered);
}

void UTBHudPlayerRow::Set(ATBHUD* InOwner, const FString& Name, EKind Kind, int32 PlayerId)
{
	if (!bLayoutReady) return;
	Owner = InOwner;
	RemoveId = FName(*FString::Printf(TEXT("Kick_%d"), PlayerId));
	NameText->SetText(FText::FromString(Name));
	const bool bTag = Kind == EKind::You || Kind == EKind::NPC;
	if (bTag) TagText->SetText(TBText::Get(Kind == EKind::NPC ? TEXT("Lobby.NPC") : TEXT("Root.Common.You")));
	TagLayer->SetVisibility(bTag ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	RemoveButton->SetVisibility(Kind == EKind::Removable ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

UButton* UTBHudPlayerRow::GetRemoveButton() const
{
	return bLayoutReady ? RemoveButton->GetButton() : nullptr;
}

bool UTBHudPlayerRow::IsRemoveShown() const
{
	return bLayoutReady && RemoveButton->IsVisible();
}

void UTBHudPlayerRow::RemoveClicked()
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxClick(RemoveId);
}

void UTBHudPlayerRow::RemoveHovered()
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxBeginCursorOver(RemoveId);
}
