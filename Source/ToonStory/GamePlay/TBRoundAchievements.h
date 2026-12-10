// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "Containers/ArrayView.h"
#include "GamePlay/TBAchievementTypes.h"
#include "TBRoundAchievements.generated.h"

class ATBGameState;
class ATBCharacter;
class ATBPlayerState;

namespace TBAchievementRules
{
	bool IsUnlockBatteryPickup(bool bVehicleUnlocked, int32 TeamTotal, int32 PersonalTotal, int32 Required);
	TArray<ETBAchievement> WinSpecials(ETBTeam Team, int32 TeamBatteries, int32 PersonalBatteries,
	                                  bool bEscapePhase, bool bFroze, int32 Taunts, bool bCollectedAllUnlockBatteries);
}

UCLASS()
class UTBRoundAchievements : public UActorComponent
{
	GENERATED_BODY()

public:
	static UTBRoundAchievements* Find(const UWorld* World);
	void BeginRound();
	void OnFrozen(ATBPlayerState* Player);
	void OnTaunt(ATBPlayerState* Player);
	void OnBatteryPickedUp(ATBPlayerState* Player, int32 TeamTotal, int32 Required);
	void OnVehicleUnlocked();
	void OnMomArrived(const ATBGameState& Match);
	void OnMirrorFreeze(ATBCharacter* Toy, TArrayView<ATBCharacter* const> Humans);
	void Award(ATBPlayerState* Player, ETBAchievement Achievement);
	void FinishRound(const ATBGameState& Match, bool bAborted);

private:
	struct FPlayerFacts
	{
		bool bFroze = false;
		int32 Taunts = 0;
		TSet<ETBAchievement> Granted;
	};

	bool bRoundActive = false;
	bool bVehicleUnlocked = false;
	TWeakObjectPtr<ATBPlayerState> AllUnlockBatteriesPlayer;
	TMap<TWeakObjectPtr<ATBPlayerState>, FPlayerFacts> Players;
};
