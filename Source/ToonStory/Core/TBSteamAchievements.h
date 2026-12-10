// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "GamePlay/TBAchievementTypes.h"
#include "TBSteamAchievements.generated.h"

class UTBAchievementData;
struct FTBSteamStatsListener;

/** Local account only. Keep pending progress across map travel. */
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
	UPROPERTY(Transient)
	TObjectPtr<UTBAchievementData> Data;
	TSharedPtr<FTBSteamStatsListener> Listener;
	FTSTicker::FDelegateHandle TickHandle;
};
