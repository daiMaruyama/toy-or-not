// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Data/TBTypes.h"

class AActor;

// サーバーが決着時の演出を選び、勝者と車の配置、次の試合への復元を管理する。
class FTBResultPresentation
{
public:
	static constexpr double DurationSeconds = 10.;
	void PrepareGarden(UWorld* World, class ATBEscapeExit* Gate);
	void DestroyGarden();
	void Begin(UWorld* World, ETBResultStyle Style);
	void PlaceWinners(UWorld* World);
	void DismountGardenPassengers(UWorld* World);
	void Clear(UWorld* World);
	bool IsPlaced() const { return bResultPlaced; }
	class ATBGardenDrive* GetGarden() const { return GardenStage.Get(); }

private:
	void PlaceVehicleWinners(UWorld* World, class ATBGameState* State);
	TWeakObjectPtr<class ATBMomStage> MomStage;
	TWeakObjectPtr<class ATBGardenDrive> GardenStage;
	bool bResultPlaced = true;
	TArray<TWeakObjectPtr<AActor>> TidyHiddenProps;
	TArray<TWeakObjectPtr<AActor>> TidyDisabledProps;
	TWeakObjectPtr<class ATBEscapeVehicle> ResultVehicle;
	TWeakObjectPtr<class ATBEscapeExit> ResultExit;
};
