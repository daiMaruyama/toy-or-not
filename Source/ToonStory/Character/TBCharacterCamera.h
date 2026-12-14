// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraTypes.h"

class ATBCharacter;
class ATBEscapeVehicle;

// キャラごとに直前の視点を保持し、運搬や乗車でのカメラ切り替えを管理する。
class FTBCharacterCamera
{
public:
	explicit FTBCharacterCamera(ATBCharacter& InOwner) : Owner(InOwner) {}

	// 運搬視点のオン・オフが変わったときだけ、キャラ側で外見を更新する。
	bool UpdateCarryCamera();
	void ApplyDrivingView(float DeltaTime, FMinimalViewInfo& OutResult);
	void ApplyCelebrationView(FMinimalViewInfo& OutResult);
	void ApplyGameplayView(float DeltaTime, FMinimalViewInfo& OutResult);
	void RememberGameplayView(const FMinimalViewInfo& View);
	bool IsCarryViewActive() const { return bCarryView; }
	bool IsBlendingCarryView() const;
	float GetGazeZoom() const { return GazeZoom; }

private:
	void ApplyViewEffects(float DeltaTime, FMinimalViewInfo& OutResult);
	void SmoothMovement(float DeltaTime, FMinimalViewInfo& OutResult);

	ATBCharacter& Owner;
	TWeakObjectPtr<ATBEscapeVehicle> DrivingCameraVehicle;
	FVector LastDrivingCameraOrigin = FVector::ZeroVector;
	FVector DrivingCameraOffset = FVector::ZeroVector;
	float DrivingCameraAimBlend = 1.f;
	float DrivingCameraSwitchTime = 0.f;
	bool bDrivingCameraBlocked = false;

	// 表示用。運ばれているかの正解はCarrier。
	bool bCarryView = false;
	// 運搬カメラを今付けている相手。途中のnullptrが届かず運ぶ人が入れ替わる場合に付け直す。
	TWeakObjectPtr<ATBCharacter> CarryViewCarrier;
	// 直前のフレームに画面へ出した視点。切替時にここからブレンドを始める。
	FMinimalViewInfo LastView;
	FVector LastActorLocation = FVector::ZeroVector;
	bool bHasLastView = false;
	FMinimalViewInfo CarryBlendFrom;
	double CarryBlendStarted = -1;
	float CarryBlendDuration = 0;
	// 段差で遅らせている目線の高さ。0 に向かって戻っていく。
	float StepOffset = 0;
	// 前フレームの視点を出した時点で運ばれていたか・しゃがんでいたか。切り替わった分の移動は段差に数えない。
	bool bLastViewCarried = false;
	bool bLastViewCrouched = false;
	// 凝視の視野の寄り具合。0で通常、1で寄りきった状態。
	float GazeZoom = 0;
	// 凝視で止まった本人の画面だけ、明度と彩度をなだらかに落とす。
	float FrozenViewBlend = 0;
};
