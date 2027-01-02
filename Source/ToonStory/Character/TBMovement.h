// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Data/TBTypes.h"
#include "TBMovement.generated.h"

/** 凍結中は横移動だけを止め、重力による落下を継続する。 */
UCLASS()
class TOONSTORY_API UTBMovement : public UCharacterMovementComponent
{
	GENERATED_BODY()
public:
	// 移動パケットのカスタムフラグでダッシュ入力を予測・再送する。
	bool bWantsToSprint = false;
	void SprintPressed();
	void SprintReleased();
	// 凝視の入力も同じく移動パケットのフラグで送る。人間のときだけ効く。
	bool bWantsToGaze = false;
	static void Pulse(const APawn* Pawn, const struct FTBPadPulse& Feedback);
	virtual bool DoJump(bool bReplayingMoves, float DeltaTime) override;
	virtual void HandleImpact(const FHitResult& Hit, float TimeSlice, const FVector& MoveDelta) override;
	virtual float GetMaxSpeed() const override;
	virtual float GetMaxAcceleration() const override;
	virtual float GetMaxBrakingDeceleration() const override;
	virtual bool CanCrouchInCurrentState() const override;
	virtual void Crouch(bool bClientSimulation = false) override;
	virtual void UnCrouch(bool bClientSimulation = false) override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
	virtual void PerformMovement(float DeltaSeconds) override;
	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;
	virtual void ApplyImpactPhysicsForces(const FHitResult& Impact, const FVector& ImpactAcceleration,
	    const FVector& ImpactVelocity) override;
	virtual void MoveAutonomous(float ClientTimeStamp, float DeltaTime, uint8 CompressedFlags,
	                            const FVector& NewAccel) override;
private:
	virtual FVector GetPenetrationAdjustment(const FHitResult& Hit) const override;
	bool bTogglePress = false;
	double NextImpactPulse = 0.;
	bool bBrushingProp = false;
	uint64 PropPushFrame = MAX_uint64;
	TSet<TWeakObjectPtr<UPrimitiveComponent>> PushedPropsThisFrame;
	void SweepPushableProps(float DeltaSeconds);
};
