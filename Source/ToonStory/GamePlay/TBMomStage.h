// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TBMomStage.generated.h"

class ACameraActor;
class ATBGameState;
class UAnimSequence;

// サーバーが勝者の足場を用意し、各端末では同じ決着時刻から玄関、子どもの反応、自由時間を再生する。
UCLASS(NotPlaceable, Transient)
class ATBMomStage : public AActor
{
	GENERATED_BODY()

public:
	ATBMomStage();
	virtual void Tick(float DeltaSeconds) override;
	void PlaceToys(const ATBGameState& State);
	static void ShowEntry(APlayerController& Player, const ATBGameState& State, TWeakObjectPtr<ACameraActor>& Camera);

private:
	void BuildRoom();
	void AddLights();
	virtual void BeginPlay() override;
	void React(float SinceCut);

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Backdrop;
	UPROPERTY()
	TObjectPtr<USceneComponent> Hinge;
	UPROPERTY()
	TObjectPtr<USceneComponent> Mom;
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Child;
	UPROPERTY()
	TObjectPtr<UAnimSequence> Surprise;

	bool bDoorHeard = false;
};
