// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "Engine/DataAsset.h"
#include "Engine/DeveloperSettings.h"
#include "GamePlay/TBAchievementTypes.h"
#include "TBAchievementData.generated.h"

USTRUCT(BlueprintType)
struct FTBWinMilestone
{
	GENERATED_BODY()

	// None は両陣営の勝利数の合計。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Achievements")
	ETBTeam Team = ETBTeam::None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Achievements", meta=(ClampMin="1"))
	int32 Wins = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Achievements")
	FString SteamApiName;
};

UCLASS(BlueprintType)
class TOONSTORY_API UTBAchievementData : public UDataAsset
{
	GENERATED_BODY()

public:
	UTBAchievementData();
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Achievements")
	FString HumanWinsStat = TEXT("human_wins");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Achievements")
	FString ToyWinsStat = TEXT("toy_wins");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Achievements")
	TArray<FTBWinMilestone> WinMilestones;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Achievements")
	TMap<ETBAchievement, FString> SpecialApiNames;
};

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Steam Achievements"))
class TOONSTORY_API UTBAchievementSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	// Steamworks に実績と統計を公開してから書き込みを有効にする。
	UPROPERTY(Config, EditAnywhere, Category="Steam")
	bool bEnableSteamWrites = false;
};
