// Copyright (c) 2026 Mochilist. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TBGardenDrive.generated.h"

class ATBGameState;
class ACameraActor;

struct FTBGardenView
{
	bool Update(APlayerController& Player, const ATBGameState& State, TWeakObjectPtr<ACameraActor>& Camera, bool& Fading);
private:
	float RevealAt = -1.f;
	bool bFixed = false;
	bool bShowingGarden = false;
};

/** 門を抜けたカット専用の庭。サーバーで生成し、各参加者に同じ床と景色を用意する。 */
UCLASS()
class TOONSTORY_API ATBGardenDrive : public AActor
{
	GENERATED_BODY()
public:
	ATBGardenDrive();
	static constexpr float GateCoverSeconds = .18f;
	static constexpr float GateRevealSeconds = .32f;
	static constexpr float ParkTime = 3.5f;
	static constexpr float FreeTime = 5.f;
	static constexpr float DismountWindow = .85f;
	static constexpr float HopSeconds = .46f;
	static constexpr float DismountGrowSeconds = .18f;
	static float CameraFieldOfView(float Seconds);

	FTransform RoadPose(float Elapsed) const;
	FTransform CameraPose(float Elapsed) const;
	FTransform GuestSpot(int32 Index) const;
	void DismountPassengers(const ATBGameState& State, class ATBEscapeVehicle& Vehicle) const;
	bool HasStage() const;
	bool IsStageVisible() const;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	UFUNCTION()
	void ApplyBoundaryMarks();
	UPROPERTY(Transient)
	TObjectPtr<class ULevelStreamingDynamic> Stage;
};
