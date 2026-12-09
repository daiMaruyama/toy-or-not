// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudPlayers.h"
#include "ToonStory.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "GameFramework/PlayerController.h"
#include "UI/TBHUD.h"
#include "UI/TBTitleChoice.h"
#include "UI/TBUIText.h"

UTBHudPlayers* UTBHudPlayers::Create(APlayerController* Owner)
{
	const TCHAR* Path = TEXT("/Game/UI/Designer/WBP_HudPlayers.WBP_HudPlayers_C");
	UClass* WidgetClass = Owner ? LoadClass<UTBHudPlayers>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn) : nullptr;
	if (Owner && !WidgetClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s が読めないので、参加者の一覧を出さない"), Path);
	}
	return WidgetClass ? CreateWidget<UTBHudPlayers>(Owner, WidgetClass) : nullptr;
}

void UTBHudPlayers::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	RowClass = LoadClass<UTBHudPlayerRow>(nullptr, TEXT("/Game/UI/Designer/Parts/WBP_HudPlayerRow.WBP_HudPlayerRow_C"), nullptr,
	    LOAD_Quiet | LOAD_NoWarn);
	bLayoutReady = RowList && TitleText && BackButton && RowClass;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_HudPlayers か WBP_HudPlayerRow に、必要な部品が足りないので、参加者の一覧を出さない"));
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	TitleText->SetText(TBText::Get(TEXT("Canvas.PausePlayers")));
	BackButton->SetCaption(TBText::Get(TEXT("Root.Common.Back")));
	BackButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::BackClicked);
	BackButton->GetButton()->OnHovered.AddDynamic(this, &ThisClass::BackHovered);
	RowList->ClearChildren();
	SetVisibility(ESlateVisibility::Collapsed);
}

void UTBHudPlayers::Show(ATBHUD* InOwner, const TArray<FTBHudPlayerEntry>& Entries)
{
	if (!bLayoutReady) return;
	Owner = InOwner;
	if (Entries != ShownEntries)
	{
		ShownEntries = Entries;
		RowList->ClearChildren();
		for (const FTBHudPlayerEntry& Entry : Entries)
		{
			auto* Row = CreateWidget<UTBHudPlayerRow>(this, RowClass);
			Row->Set(InOwner, Entry.Name, Entry.Kind, Entry.PlayerId);
			RowList->AddChildToVerticalBox(Row);
		}
	}
	SetVisibility(ESlateVisibility::Visible);
}

void UTBHudPlayers::Hide()
{
	if (GetVisibility() != ESlateVisibility::Collapsed) SetVisibility(ESlateVisibility::Collapsed);
}

UButton* UTBHudPlayers::GetBackButton() const
{
	return bLayoutReady ? BackButton->GetButton() : nullptr;
}

int32 UTBHudPlayers::GetRowCount() const
{
	return bLayoutReady ? RowList->GetChildrenCount() : 0;
}

UTBHudPlayerRow* UTBHudPlayers::GetRow(int32 Index) const
{
	return bLayoutReady ? Cast<UTBHudPlayerRow>(RowList->GetChildAt(Index)) : nullptr;
}

void UTBHudPlayers::BackClicked()
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxClick(TEXT("ClosePlayers"));
}

void UTBHudPlayers::BackHovered()
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxBeginCursorOver(TEXT("ClosePlayers"));
}
