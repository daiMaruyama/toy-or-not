// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "GamePlay/TBRoundAchievements.h"
#include "Core/TBController.h"
#include "Core/TBGameMode.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Engine/World.h"

namespace
{
	ATBController* Recipient(ATBPlayerState* Player)
	{
		return IsValid(Player) && !Player->IsABot() && !Player->IsSpectator() && !Player->IsInactive() &&
		    (Player->Team == ETBTeam::Human || Player->Team == ETBTeam::Toy)
		    ? Cast<ATBController>(Player->GetOwner()) : nullptr;
	}
}

UTBRoundAchievements* UTBRoundAchievements::Find(const UWorld* World)
{
	const auto* Mode = World ? World->GetAuthGameMode<ATBGameMode>() : nullptr;
	return Mode ? Mode->RoundAchievements.Get() : nullptr;
}

void UTBRoundAchievements::BeginRound()
{
	Players.Reset();
	AllUnlockBatteriesPlayer.Reset();
	bVehicleUnlocked = false;
	bRoundActive = true;
}

void UTBRoundAchievements::OnFrozen(ATBPlayerState* Player)
{
	if (bRoundActive && Recipient(Player)) Players.FindOrAdd(Player).bFroze = true;
}

void UTBRoundAchievements::OnTaunt(ATBPlayerState* Player)
{
	if (!bRoundActive || !Recipient(Player)) return;
	auto& Facts = Players.FindOrAdd(Player);
	// The threshold is the only use of the count.
	Facts.Taunts = FMath::Min(Facts.Taunts + 1, 100);
	Award(Player, ETBAchievement::Taunted);
}

void UTBRoundAchievements::OnBatteryPickedUp(ATBPlayerState* Player, int32 TeamTotal, int32 Required)
{
	// Snapshot the actual threshold pickup, even if more batteries are picked up before the next GameMode tick.
	if (bRoundActive && !bVehicleUnlocked && Required > 0 && TeamTotal == Required && Recipient(Player) &&
	    Player->Items == Required)
	{
		AllUnlockBatteriesPlayer = Player;
	}
}

void UTBRoundAchievements::OnVehicleUnlocked()
{
	if (bRoundActive) bVehicleUnlocked = true;
}

void UTBRoundAchievements::OnMomArrived(const ATBGameState& Match)
{
	for (APlayerState* Player : Match.PlayerArray)
		Award(Cast<ATBPlayerState>(Player), ETBAchievement::MomArrived);
}

void UTBRoundAchievements::Award(ATBPlayerState* Player, ETBAchievement Achievement)
{
	auto* Controller = bRoundActive ? Recipient(Player) : nullptr;
	if (!Controller) return;
	auto& Granted = Players.FindOrAdd(Player).Granted;
	if (Granted.Contains(Achievement)) return;
	Granted.Add(Achievement);
	FTBAchievementGrant Grant;
	Grant.Id = FGuid::NewGuid();
	Grant.Specials.Add(Achievement);
	Controller->ClientRecordAchievements(Grant);
}

void UTBRoundAchievements::FinishRound(const ATBGameState& Match, bool bAborted)
{
	if (!bRoundActive) return;
	bRoundActive = false;
	if (bAborted) return;
	for (APlayerState* Entry : Match.PlayerArray)
	{
		auto* Player = Cast<ATBPlayerState>(Entry);
		auto* Controller = Recipient(Player);
		if (!Controller || !Match.DidPlayerWin(Player)) continue;
		const auto* Facts = Players.Find(Player);
		FTBAchievementGrant Grant;
		Grant.Id = FGuid::NewGuid();
		Grant.WinningTeam = Player->Team;
		if (Player->Team == ETBTeam::Human)
		{
			if (Match.Collected == 0) Grant.Specials.Add(ETBAchievement::NoBatteryHumanWin);
			if (Match.bEscapePhase) Grant.Specials.Add(ETBAchievement::HumanWonAfterEscapePhase);
		}
		else
		{
			if (!Facts || !Facts->bFroze) Grant.Specials.Add(ETBAchievement::NoFreezeWin);
			if (Facts && Facts->Taunts >= 100) Grant.Specials.Add(ETBAchievement::Taunt100Win);
			if (Player->Items == 0) Grant.Specials.Add(ETBAchievement::NoPersonalBatteryWin);
			if (bVehicleUnlocked && AllUnlockBatteriesPlayer.Get() == Player)
				Grant.Specials.Add(ETBAchievement::AllUnlockBatteriesWin);
		}
		Controller->ClientRecordAchievements(Grant);
	}
}
