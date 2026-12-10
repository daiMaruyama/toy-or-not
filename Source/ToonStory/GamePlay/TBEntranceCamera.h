// Copyright (c) 2026 Mochilist. All Rights Reserved.
#pragma once
#include "Camera/CameraActor.h"
#include "TBEntranceCamera.generated.h"

class ATBHumanEntrance;

/** 人間プレイヤーの画面だけに表示する入場演出。通信による複製は行わない。 */
UCLASS()
class ATBEntranceCamera : public ACameraActor
{
	GENERATED_BODY()
public:
	ATBEntranceCamera();
	void Stage(const ATBHumanEntrance& Entrance);
	// このカメラで扉が閉じる瞬間をまたいだときだけ true。
	bool Pose(float Seconds, FVector& Eye, FRotator& Look, float& FOV);
	void HideOriginalDoor(TSet<FPrimitiveComponentId>& Hidden) const;
private:
	void StageBear(const ATBHumanEntrance& Entrance);
	void PoseBear(float T, float Peek, float Shut, const FQuat& Swing);
	void PlaceBearAtEdge(const FVector& Edge, const FVector& Inward, const FVector& Paw, float Engage, float HideDistance);
	FVector PoseBearPush(float T, float Shut, float Engage);
	void StepBearFeet(float Seconds);
	void PoseHatch(float T, float Open, float Peek, float Shut, float Push, FVector& Eye, FVector& Aim);
	FTransform RestArm;
	FName PawBone;
	FName FreeArmBone;
	FTransform RestFreeArm;
	FTransform RestHead;
	float PawSide = 1.f;
	FTransform RestThighs[2];
	FVector LastStepPosition = FVector::ZeroVector;
	float LastStepTime = -1.f;
	double WalkDistance = 0.;
	UPROPERTY() TObjectPtr<class USkinnedMeshComponent> FeaturedToy;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Leaf;
	UPROPERTY() TObjectPtr<class USkeletalMesh> BearMesh;
	UPROPERTY() TSubclassOf<AActor> DuckVisualClass;
	UPROPERTY() TObjectPtr<class UPointLightComponent> Fill;
	TArray<TWeakObjectPtr<class UPrimitiveComponent>> Original;
	FTransform Closed;
	FQuat HatchOpen;
	FVector DoorBase;
	FVector Along, Toward;
	float Width = 100.f;
	float HatchHalfLength = 0.f;
	double StandingZ = 0.;
	bool bPeekFromRightJamb = false;
	bool bAwaitingDoorImpact = false;
	bool bResidential = false;
	bool bHatch = false;
};
