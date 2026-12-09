// Copyright (c) 2026 Mochilist. All Rights Reserved.
#include "UI/TBUIText.h"
#include "TBHUD.h"
#include "UI/TBHudConfirm.h"
#include "UI/TBHudPlayers.h"
#include "TBPaperStyle.h"
#include "Core/TBController.h"
#include "Core/TBGameState.h"
#include "GameFramework/PlayerState.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"

bool ATBHUD::HandleSafetyClick(FName Name)
{
	auto* PC = Cast<ATBController>(GetOwningPlayerController());
	auto* State = GetWorld()->GetGameState<ATBGameState>();
	if (!PC || !State)
	{
		return false;
	}
	if (Name == TEXT("Players"))
	{
		bPlayersOpen = true;
		KickSelection.Reset();
		return true;
	}
	// Lobby rows open the same confirmation used by the in-match participant list.
	if (!bPlayersOpen && State->Phase == ETBPhase::Lobby && bLobbySettingsOpen && !bStagePickerOpen &&
	    PC->HasAuthority() && !State->bTravelPending)
	{
		for (APlayerState* Player : State->PlayerArray)
		{
			if (Player && !Player->IsABot() && Player != PC->PlayerState &&
			    Name == FName(*FString::Printf(TEXT("Kick_%d"), Player->GetPlayerId())))
			{
				KickSelection = Player;
				bPlayersOpen = true;
				return true;
			}
		}
	}
	if (bPlayersOpen)
	{
		if (Name == TEXT("ClosePlayers"))
		{
			bPlayersOpen = false;
			KickSelection.Reset();
		}
		else if (Name == TEXT("CancelKick"))
		{
			bPlayersOpen = State->Phase != ETBPhase::Lobby;
			KickSelection.Reset();
		}
		else if (Name == TEXT("ConfirmKick"))
		{
			if (PC->HasAuthority() && !State->bTravelPending && KickSelection.IsValid() && State->PlayerArray.Contains(KickSelection.Get()))
			{
				PC->ServerKickPlayer(KickSelection->GetPlayerId());
			}
			bPlayersOpen = State->Phase != ETBPhase::Lobby;
			KickSelection.Reset();
		}
		else if (PC->HasAuthority() && !KickSelection.IsValid())
		{
			for (APlayerState* Player : State->PlayerArray)
			{
				if (Player && !Player->IsABot() && Player != PC->PlayerState &&
				    Name == FName(*FString::Printf(TEXT("Kick_%d"), Player->GetPlayerId())))
				{
					KickSelection = Player;
					break;
				}
			}
		}
		return true;
	}
	if (Name == TEXT("Unstuck"))
	{
		PC->ServerUnstuck();
		return true;
	}
	return false;
}

void ATBHUD::DrawPlayers()
{
	auto* PC = Cast<ATBController>(GetOwningPlayerController());
	auto* State = GetWorld()->GetGameState<ATBGameState>();
	if (!PC || !State)
	{
		return;
	}
	if (KickSelection.IsValid() && !State->PlayerArray.Contains(KickSelection.Get())) KickSelection.Reset();
	if (KickSelection.IsValid())
	{
		DrawConfirmation(FText::Format(TBText::Get(TEXT("Root.Players.ConfirmName")), FText::FromString(KickSelection->GetPlayerName())).ToString(),
		    TBText::String(TEXT("Root.Players.Rejoin")), TEXT("CancelKick"), TEXT("ConfirmKick"), TBText::String(TEXT("Root.Players.Kick")));
		return;
	}
	// 見た目と配置は WBP_HudPlayers が持つ。ここは、行に入れる名前と種類を集めて渡すだけ。最大 8 行。
	const bool bCanRemove = PC->HasAuthority() && !State->bTravelPending;
	TArray<FTBHudPlayerEntry> Entries;
	for (APlayerState* Player : State->PlayerArray)
	{
		if (!Player || Entries.Num() >= 8) continue;
		FTBHudPlayerEntry& Entry = Entries.AddDefaulted_GetRef();
		Entry.Name = Player->GetPlayerName();
		Entry.PlayerId = Player->GetPlayerId();
		Entry.Kind = Player == PC->PlayerState || Player->IsABot()
		    ? (Player->IsABot() ? UTBHudPlayerRow::EKind::NPC : UTBHudPlayerRow::EKind::You)
		    : (bCanRemove ? UTBHudPlayerRow::EKind::Removable : UTBHudPlayerRow::EKind::Plain);
	}
	if (UTBHudPlayers* Widget = EnsurePlayersWidget())
	{
		Widget->Show(this, Entries);
		bPlayersWanted = true;
	}
}

UTBHudPlayers* ATBHUD::EnsurePlayersWidget()
{
	if (PlayersWidget) return PlayersWidget;
	if (bPlayersWidgetFailed) return nullptr;
	PlayersWidget = UTBHudPlayers::Create(GetOwningPlayerController());
	if (!PlayersWidget)
	{
		bPlayersWidgetFailed = true;
		return nullptr;
	}
	PlayersWidget->AddToViewport(54);
	return PlayersWidget;
}

void ATBHUD::DrawConfirmation(const FString& Question, const FString& Detail, FName Cancel, FName Confirm, const FString& Action)
{
	// 見た目と配置は WBP_HudConfirm が持つ。ここは文字と、押下・カーソルの伝え先を渡すだけ。
	if (UTBHudConfirm* Widget = EnsureConfirmWidget())
	{
		Widget->Show(this, Question, Detail, Cancel, Confirm, Action);
		bConfirmWanted = true;
	}
}

UTBHudConfirm* ATBHUD::EnsureConfirmWidget()
{
	if (ConfirmWidget) return ConfirmWidget;
	if (bConfirmWidgetFailed) return nullptr;
	ConfirmWidget = UTBHudConfirm::Create(GetOwningPlayerController());
	if (!ConfirmWidget)
	{
		bConfirmWidgetFailed = true;
		return nullptr;
	}
	ConfirmWidget->AddToViewport(55);
	return ConfirmWidget;
}
