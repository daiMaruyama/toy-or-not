// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "GamePlay/TBAchievementTypes.h"
#include "TBSteamAchievements.generated.h"

struct FTBSteamStatsListener;

/** この端末のSteamアカウントにだけ記録する。マップを移動しても送信待ちの記録を保持する。 */
UCLASS()
class UTBSteamAchievements : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	void Enqueue(const FTBAchievementGrant& Grant);

private:
	friend struct FTBSteamStatsListener;
	bool Tick(float DeltaSeconds);
	void OnStored(bool bSuccess);

	struct FPendingBatch
	{
		TArray<FString> Unlocks;
		int32 HumanWins = 0;
		int32 ToyWins = 0;
	};
	TSet<FGuid> Received;
	FPendingBatch Pending;
	FPendingBatch Sending;
	int32 HumanTarget = INDEX_NONE;
	int32 ToyTarget = INDEX_NONE;
	bool bInFlight = false;
	bool bHasBatch = false;
	uint64 AccountId = 0;
	int32 ConfiguredAppId = 0;
	TSharedPtr<FTBSteamStatsListener> Listener;
	FTSTicker::FDelegateHandle TickHandle;
};
