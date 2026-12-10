// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "GamePlay/TBRoundAchievements.h"
#include "Character/TBCharacter.h"
#include "Core/TBController.h"
#include "Core/TBGameMode.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Engine/World.h"
#include "GamePlay/TBToyObservation.h"

namespace
{
	ATBController* Recipient(ATBPlayerState* Player)
	{
		return IsValid(Player) && !Player->IsABot() && !Player->IsSpectator() && !Player->IsInactive() &&
		    (Player->Team == ETBTeam::Human || Player->Team == ETBTeam::Toy)
		    ? Cast<ATBController>(Player->GetOwner()) : nullptr;
	}
}

bool TBAchievementRules::IsUnlockBatteryPickup(bool bVehicleUnlocked, int32 TeamTotal, int32 PersonalTotal, int32 Required)
{
	return !bVehicleUnlocked && Required > 0 && TeamTotal == Required && PersonalTotal == Required;
}

TArray<ETBAchievement> TBAchievementRules::WinSpecials(ETBTeam Team, int32 TeamBatteries, int32 PersonalBatteries,
                                                    bool bEscapePhase, bool bFroze, int32 Taunts, bool bCollectedAllUnlockBatteries)
{
	TArray<ETBAchievement> Specials;
	if (Team == ETBTeam::Human)
	{
		if (TeamBatteries == 0) Specials.Add(ETBAchievement::NoBatteryHumanWin);
		if (bEscapePhase) Specials.Add(ETBAchievement::HumanWonAfterEscapePhase);
	}
	else if (Team == ETBTeam::Toy)
	{
		if (!bFroze) Specials.Add(ETBAchievement::NoFreezeWin);
		if (Taunts >= 100) Specials.Add(ETBAchievement::Taunt100Win);
		if (PersonalBatteries == 0) Specials.Add(ETBAchievement::NoPersonalBatteryWin);
		if (bCollectedAllUnlockBatteries) Specials.Add(ETBAchievement::AllUnlockBatteriesWin);
	}
	return Specials;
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
	// 100回に達したかだけを使うので、それ以上は数えない。
	Facts.Taunts = FMath::Min(Facts.Taunts + 1, 100);
	Award(Player, ETBAchievement::Taunted);
}

void UTBRoundAchievements::OnBatteryPickedUp(ATBPlayerState* Player, int32 TeamTotal, int32 Required)
{
	// 次のフレームまでに追加で拾われても、必要数に達した瞬間の回収者を記録する。
	if (bRoundActive && Recipient(Player) &&
	    TBAchievementRules::IsUnlockBatteryPickup(bVehicleUnlocked, TeamTotal, Player->Items, Required))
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

void UTBRoundAchievements::OnMirrorFreeze(ATBCharacter* Toy, TArrayView<ATBCharacter* const> Humans)
{
	if (!bRoundActive) return;
	TArray<ATBPlayerState*, TInlineAllocator<4>> MirrorObservers;
	for (auto* Human : Humans)
	{
		if (!Toy->CanBeFrozenBy(Human)) continue;
		const auto Source = TB::ClassifyToyGaze(Toy, Human);
		if (Source == TB::EToyGazeSource::Direct) return;
		if (Source == TB::EToyGazeSource::Mirror) MirrorObservers.Add(Human->TBPS());
	}
	for (auto* Observer : MirrorObservers) Award(Observer, ETBAchievement::MirrorFreeze);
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
		Grant.Specials = TBAchievementRules::WinSpecials(Player->Team, Match.Collected, Player->Items,
		    Match.bEscapePhase, Facts && Facts->bFroze, Facts ? Facts->Taunts : 0,
		    bVehicleUnlocked && AllUnlockBatteriesPlayer.Get() == Player);
		Controller->ClientRecordAchievements(Grant);
	}
}
