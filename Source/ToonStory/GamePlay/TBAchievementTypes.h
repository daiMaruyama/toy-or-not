// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Data/TBTypes.h"
#include "TBAchievementTypes.generated.h"

UENUM(BlueprintType)
enum class ETBAchievement : uint8
{
	NoFreezeWin, NoBatteryHumanWin, BoxEscape, MomArrived, DriverEscape,
	Taunted, Taunt100Win, NoPersonalBatteryWin, AllUnlockBatteriesWin,
	Rescued, LastToyRescue, HumanWonAfterEscapePhase, MirrorFreeze
};

USTRUCT()
struct FTBAchievementGrant
{
	GENERATED_BODY()

	UPROPERTY()
	FGuid Id;
	UPROPERTY()
	ETBTeam WinningTeam = ETBTeam::None;
	UPROPERTY()
	TArray<ETBAchievement> Specials;
};
