// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBMovement.h"
#include "Character/TBCharacter.h"
#include "Character/TBCharacterGeometry.h"
#include "Character/TBNPCController.h"
#include "Data/TBCharacterData.h"
#include "Data/TBRuleData.h"
#include "GamePlay/TBRuleMath.h"
#include "GameFramework/PhysicsVolume.h"
#include "Core/TBPlayerState.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBGameState.h"
#include "Components/PrimitiveComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Core/TBGameUserSettings.h"
#include "Input/TBKeyLabels.h"
#include "GameFramework/PlayerController.h"

void UTBMovement::SprintPressed()
{
	const auto* PC = CharacterOwner ? Cast<APlayerController>(CharacterOwner->GetController()) : nullptr;
	if (!PC || PC->IsMoveInputIgnored()) return;
	// 表示中の機器ではなく、今回押された割り当てで判定する。Shiftは常に長押し。
	const auto* Settings = UTBGameUserSettings::Get();
	TB::FKeyboardKey Pad;
	bTogglePress = Settings && Settings->UsesToggleSprint() && TB::FindDeviceKey(PC, TB::Keys::ToySprint, Pad, true) && PC->IsInputKeyDown(Pad.Key);
	bWantsToSprint = !bTogglePress || !bWantsToSprint;
}

void UTBMovement::SprintReleased()
{
	if (!bTogglePress) bWantsToSprint = false;
	bTogglePress = false;
}

void UTBMovement::Pulse(const APawn* Pawn, const FTBPadPulse& Feedback)
{
	auto* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC || !PC->IsLocalController() || !TB::UsingGamepad()) return;
	const auto* Settings = UTBGameUserSettings::Get();
	const float Strength = Settings ? Settings->GetRumble() * Feedback.Strength : 0.f;
	if (Strength > 0.f && Feedback.Duration > 0.f)
		PC->PlayDynamicForceFeedback(Strength, Feedback.Duration, true, true, true, true);
}

bool UTBMovement::DoJump(bool bReplayingMoves, float DeltaTime)
{
	const bool bGrounded = IsMovingOnGround();
	if (!Super::DoJump(bReplayingMoves, DeltaTime)) return false;
	if (bGrounded && !bReplayingMoves) Pulse(CharacterOwner, TB::ConfigData().Controls.JumpPulse);
	return true;
}

void UTBMovement::HandleImpact(const FHitResult& Hit, float TimeSlice, const FVector& MoveDelta)
{
	if (-FVector::DotProduct(Velocity, Hit.ImpactNormal) > 250. && GetWorld()->GetTimeSeconds() >= NextImpactPulse)
	{
		NextImpactPulse = GetWorld()->GetTimeSeconds() + .25;
		Pulse(CharacterOwner, TB::ConfigData().Controls.ImpactPulse);
	}
	Super::HandleImpact(Hit, TimeSlice, MoveDelta);
}

void UTBMovement::ApplyImpactPhysicsForces(const FHitResult& Impact, const FVector& ImpactAcceleration,
    const FVector& ImpactVelocity)
{
	auto* Part = Impact.GetComponent();
	if (!Part || !Part->ComponentHasTag(TEXT("TBPushable")))
	{
		Super::ApplyImpactPhysicsForces(Impact, ImpactAcceleration, ImpactVelocity);
		return;
	}
	// Small props use a modest server-authoritative push instead of the default
	// character force, which is tuned for much heavier physics objects.
	if (!CharacterOwner || !CharacterOwner->HasAuthority() || !Part->IsSimulatingPhysics() ||
	    Part->ComponentHasTag(TEXT("TBHandPushProp"))) return;
	const FVector Direction = FVector(ImpactVelocity.X, ImpactVelocity.Y, 0).GetSafeNormal();
	const auto* Pawn = Cast<ATBCharacter>(CharacterOwner);
	if (!Pawn) return;
	const bool bHuman = Pawn->IsHuman();
	const float DesiredSpeed = FMath::Min(float(ImpactVelocity.Size2D()) * (bHuman ? 1.25f : .8f), bHuman ? 360.f : 100.f);
	const float CurrentSpeed = FVector::DotProduct(Part->GetPhysicsLinearVelocity(), Direction);
	const float DeltaSpeed = FMath::Clamp(DesiredSpeed - CurrentSpeed, 0.f, bHuman ? 280.f : 65.f);
	if (!Direction.IsNearlyZero() && DeltaSpeed > 0)
	{
		// Sweep and blocking-impact callbacks can report the same contact before
		// Chaos consumes its queued impulse. Do not apply that push twice.
		if (PropPushFrame != GFrameCounter)
		{
			PropPushFrame = GFrameCounter;
			PushedPropsThisFrame.Reset();
		}
		if (PushedPropsThisFrame.Contains(Part)) return;
		PushedPropsThisFrame.Add(Part);
		float Impulse = Part->GetMass() * DeltaSpeed;
		if (Part->ComponentHasTag(TEXT("TBBumpProp"))) Impulse = FMath::Min(Impulse, bHuman ? 70.f : 9.f);
		// 押し続ける物の端に毎フレーム回転を加えると、角がおもちゃを巻き込む。
		if (!bHuman && Part->GetCollisionResponseToChannel(ECC_GameTraceChannel1) == ECR_Block)
		{
			Part->AddImpulse(Direction * Impulse);
		}
		else
		{
			Part->AddImpulseAtLocation(Direction * Impulse, Impact.ImpactPoint);
		}
	}
}

FVector UTBMovement::GetPenetrationAdjustment(const FHitResult& Hit) const
{
	const FVector Adjustment = Super::GetPenetrationAdjustment(Hit);
	const auto* Part = Hit.GetComponent();
	if (!Hit.bStartPenetrating || Hit.PenetrationDepth > 1.f || !IsMovingOnGround() ||
	    !Part || !Part->ComponentHasTag(TEXT("TBPushable")) ||
	    !UpdatedPrimitive || UpdatedPrimitive->GetCollisionObjectType() != ECC_GameTraceChannel1)
	{
		return Adjustment;
	}
	// 車輪などの斜面から離れる際に床へ押し込まれないよう、水平方向に少し余裕を取る。
	const FVector Away = Adjustment.GetSafeNormal2D();
	if (Away.IsNearlyZero()) return Adjustment;
	return ConstrainDirectionToPlane(Away * (Adjustment.Size() + .25));
}

void UTBMovement::SweepPushableProps(float DeltaSeconds)
{
	bBrushingProp = false;
	const FVector Approach = (Velocity + Acceleration * DeltaSeconds) * FVector(1, 1, 0);
	if (!CharacterOwner || Approach.IsNearlyZero() || !UpdatedComponent) return;
	const auto* Capsule = CharacterOwner->GetCapsuleComponent();
	const FVector Start = Capsule->GetComponentLocation();
	FCollisionObjectQueryParams Types(ECC_PhysicsBody);
	Types.AddObjectTypesToQuery(ECC_WorldDynamic);
	TArray<FHitResult> Contacts;
	GetWorld()->SweepMultiByObjectType(Contacts, Start, Start + Approach * DeltaSeconds, Capsule->GetComponentQuat(),
	    Types, Capsule->GetCollisionShape(), FCollisionQueryParams(SCENE_QUERY_STAT(TBPushableSweep), false, CharacterOwner));
	for (const auto& Hit : Contacts)
	{
		auto* Part = Hit.GetComponent();
		if (!Part || !Part->ComponentHasTag(TEXT("TBPushable")) ||
		    FVector::DotProduct(Approach, Part->Bounds.Origin - Start) <= 0) continue;
		FHitResult Contact = Hit;
		if (Hit.bStartPenetrating) Contact.ImpactPoint = Part->Bounds.Origin;
		// The object query excludes static walls; check occlusion before applying contact effects.
		if (!TB::ClearPath(CharacterOwner, Hit.GetActor(), Start, Contact.ImpactPoint)) continue;
		bBrushingProp |= Part->GetCollisionResponseToChannel(ECC_GameTraceChannel1) == ECR_Block;
		ApplyImpactPhysicsForces(Contact, Acceleration, Approach);
	}
}

namespace
{
	class FTBSavedMove : public FSavedMove_Character
	{
	public:
		bool bSavedSprint = false;
		bool bSavedGaze = false;
		virtual void Clear() override
		{
			Super::Clear();
			bSavedSprint = false;
			bSavedGaze = false;
		}
		virtual uint8 GetCompressedFlags() const override
		{
			return Super::GetCompressedFlags() | (bSavedSprint ? FLAG_Custom_0 : 0) | (bSavedGaze ? FLAG_Custom_1 : 0);
		}
		virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* Character, float MaxDelta) const override
		{
			const auto* Next = static_cast<const FTBSavedMove*>(NewMove.Get());
			return bSavedSprint == Next->bSavedSprint && bSavedGaze == Next->bSavedGaze &&
			       Super::CanCombineWith(NewMove, Character, MaxDelta);
		}
		virtual void SetMoveFor(ACharacter* Character, float Delta, const FVector& Accel,
		                        FNetworkPredictionData_Client_Character& Data) override
		{
			Super::SetMoveFor(Character, Delta, Accel, Data);
			const auto* Movement = CastChecked<UTBMovement>(Character->GetCharacterMovement());
			bSavedSprint = Movement->bWantsToSprint;
			bSavedGaze = Movement->bWantsToGaze;
		}
		virtual void PrepMoveFor(ACharacter* Character) override
		{
			Super::PrepMoveFor(Character);
			auto* Movement = CastChecked<UTBMovement>(Character->GetCharacterMovement());
			Movement->bWantsToSprint = bSavedSprint;
			Movement->bWantsToGaze = bSavedGaze;
		}

	private:
		using Super = FSavedMove_Character;
	};

	class FTBClientPredictionData : public FNetworkPredictionData_Client_Character
	{
	public:
		explicit FTBClientPredictionData(const UCharacterMovementComponent& Movement)
		    : FNetworkPredictionData_Client_Character(Movement)
		{
		}
		virtual FSavedMovePtr AllocateNewMove() override
		{
			return FSavedMovePtr(new FTBSavedMove());
		}
	};
} // namespace

bool UTBMovement::CanCrouchInCurrentState() const
{
	const auto* Pawn = Cast<ATBCharacter>(CharacterOwner);
	// Frozen custom movement must preserve the established toy pose. It cannot
	// start a new fall while watched, and human crouching keeps the engine rules.
	if (Pawn && Pawn->TBPS() && Pawn->TBPS()->Team == ETBTeam::Toy && Pawn->IsGazeFrozen() &&
	    !Pawn->IsPhysicsLocked() && Pawn->bIsCrouched && MovementMode == MOVE_Custom && CustomMovementMode == 1)
		return true;
	return Super::CanCrouchInCurrentState();
}

void UTBMovement::Crouch(bool bClientSimulation)
{
	const auto* Pawn = Cast<ATBCharacter>(CharacterOwner);
	if (Pawn && Pawn->TBPS() && Pawn->TBPS()->Team == ETBTeam::Toy)
	{
		if (!HasValidData() || (!bClientSimulation && !CanCrouchInCurrentState())) return;
		// Reuse the networked stance flag without the human capsule resize or mesh smoothing offset.
		if (!bClientSimulation) CharacterOwner->SetIsCrouched(true);
		CharacterOwner->OnStartCrouch(0, 0);
		return;
	}
	Super::Crouch(bClientSimulation);
}

void UTBMovement::UnCrouch(bool bClientSimulation)
{
	const auto* Pawn = Cast<ATBCharacter>(CharacterOwner);
	// Keep the visible frozen pose, but never overwrite bWantsToCrouch: release must
	// reach the server and complete as soon as the toy thaws. Replication still applies.
	if (!bClientSimulation && Pawn && Pawn->TBPS() && Pawn->TBPS()->Team == ETBTeam::Toy &&
	    Pawn->IsGazeFrozen() && !Pawn->IsPhysicsLocked() && Pawn->bIsCrouched) return;
	if (HasValidData() && Pawn && Pawn->TBPS() &&
	    (Pawn->TBPS()->Team == ETBTeam::Toy ||
	     FMath::IsNearlyEqual(CharacterOwner->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight(), TBCharacterGeometry::ToyHalfHeight)))
	{
		// CDO dimensions describe a human; growing a toy back to those dimensions would pop it upward.
		if (!bClientSimulation) CharacterOwner->SetIsCrouched(false);
		CharacterOwner->OnEndCrouch(0, 0);
		return;
	}
	Super::UnCrouch(bClientSimulation);
}

float UTBMovement::GetMaxAcceleration() const
{
	const auto* Pawn = Cast<ATBCharacter>(CharacterOwner);
	return Pawn && Pawn->IsHuman() && IsMovingOnGround()
	    ? TB::CharacterData().Human.GroundAcceleration : Super::GetMaxAcceleration();
}

float UTBMovement::GetMaxBrakingDeceleration() const
{
	const auto* Pawn = Cast<ATBCharacter>(CharacterOwner);
	return Pawn && Pawn->IsHuman() && IsMovingOnGround()
	    ? TB::CharacterData().Human.GroundBraking : Super::GetMaxBrakingDeceleration();
}

float UTBMovement::GetMaxSpeed() const
{
	const auto* Character = Cast<ATBCharacter>(CharacterOwner);
	if (Character && Character->IsMovementLocked())
	{
		return 0.f;
	}
	if (Character && Character->TBPS() && Character->TBPS()->Team == ETBTeam::Toy && (IsMovingOnGround() || IsFalling()))
	{
		float Speed = bWantsToSprint ? TB::CharacterData().Toy.SprintSpeed : Super::GetMaxSpeed();
		// 凝視されている間は遅くなる。
		if (Character->TBPS()->GazeState == ETBGazeState::Gazed)
			Speed *= FMath::Clamp(TB::Rules().Gaze.GazedToySpeedRatio, 0.f, 1.f);
		return bBrushingProp ? .85f * Speed : Speed;
	}
	float Speed = Super::GetMaxSpeed();
	if (Character && Character->IsHuman())
	{
		if (const auto* NPC = Cast<ATBNPCController>(Character->GetController()))
			Speed *= FMath::Clamp(NPC->HumanSpeedScale, .1f, 1.f);
		// 凝視中は遅く歩く。しゃがみ・運搬の速さにも掛かる。
		if (bWantsToGaze)
			Speed *= FMath::Clamp(TB::Rules().Gaze.WalkSpeedRatio, .1f, 1.f);
	}
	return Speed;
}

void UTBMovement::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	bWantsToGaze = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;
}

FNetworkPredictionData_Client* UTBMovement::GetPredictionData_Client() const
{
	if (!ClientPredictionData)
	{
		auto* MutableThis = const_cast<UTBMovement*>(this);
		MutableThis->ClientPredictionData = new FTBClientPredictionData(*this);
	}
	return ClientPredictionData;
}

void UTBMovement::PerformMovement(float DeltaSeconds)
{
	const auto* ToyCharacter = Cast<ATBCharacter>(CharacterOwner);
	if (ToyCharacter && ToyCharacter->IsPhysicsLocked())
	{
		StopMovementImmediately();
		return;
	}
	if (ToyCharacter && ToyCharacter->IsGazeFrozen())
	{
		// 移動予測・補正を維持し、凍結中は鉛直方向だけ動かす。
		if (ToyCharacter->TBPS() && ToyCharacter->TBPS()->Team == ETBTeam::Toy && !CharacterOwner->bIsCrouched)
			bWantsToCrouch = false;
		if (MovementMode != MOVE_Custom || CustomMovementMode != 1)
		{
			SetMovementMode(MOVE_Custom, 1);
		}
		Acceleration = FVector::ZeroVector;
		CharacterOwner->StopJumping();
	}
	else if (MovementMode == MOVE_Custom && CustomMovementMode == 1)
	{
		SetMovementMode(MOVE_Falling);
	}
	// 足場への接地とエモートの判定を保ちながら、舞台の並びを維持する。
	const auto* State = TB::GS(GetWorld());
	const bool bOnMomStage = State && State->Phase == ETBPhase::Results && State->ResultStyle == ETBResultStyle::MomArrival;
	if (bOnMomStage) bWantsToCrouch = false;
	if (bOnMomStage || (ToyCharacter && ToyCharacter->IsToyFallen()))
	{
		Acceleration = FVector::ZeroVector;
		Velocity.X = Velocity.Y = 0;
		CharacterOwner->StopJumping();
	}
	SweepPushableProps(DeltaSeconds);
	Super::PerformMovement(DeltaSeconds);
	bBrushingProp = false;
}

// 凍結中の専用物理。横速度と上昇を止め、落下と床の衝突を処理する。
void UTBMovement::PhysCustom(float DeltaSeconds, int32 Iterations)
{
	if (CustomMovementMode != 1)
	{
		Super::PhysCustom(DeltaSeconds, Iterations);
		return;
	}
	if (!UpdatedComponent || DeltaSeconds < MIN_TICK_TIME)
	{
		return;
	}
	// Preserve walking's floor clearance when freezing; gravity must not close that gap.
	FindFloor(UpdatedComponent->GetComponentLocation(), CurrentFloor, false);
	if (CurrentFloor.IsWalkableFloor() && CurrentFloor.GetDistanceToFloor() <= MAX_FLOOR_DIST &&
	    CurrentFloor.GetDistanceToFloor() >= MIN_FLOOR_DIST && Velocity.Z <= 0)
	{
		Velocity = FVector::ZeroVector;
		return;
	}
	// 静止した床を前提とし、斜面の滑りや移動床には対応しない。
	Velocity.X = 0;
	Velocity.Y = 0;
	Velocity.Z = TBRuleMath::FrozenVerticalSpeed(Velocity.Z);
	const float OldZ = Velocity.Z;
	const auto* Volume = GetPhysicsVolume();
	Velocity.Z = FMath::Max(Velocity.Z + GetGravityZ() * DeltaSeconds, -(Volume ? Volume->TerminalVelocity : 4000.f));
	const FVector Delta(0, 0, (OldZ + Velocity.Z) * .5f * DeltaSeconds);
	FHitResult Hit;
	SafeMoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), true, Hit);
	if (Hit.IsValidBlockingHit() && Hit.Normal.Z > 0)
	{
		Velocity.Z = 0;
		FindFloor(UpdatedComponent->GetComponentLocation(), CurrentFloor, false);
		if (CurrentFloor.IsWalkableFloor()) AdjustFloorHeight();
	}
}

// サーバーが受け取った移動入力にも、凍結・運搬中の制限を適用する。
void UTBMovement::MoveAutonomous(float ClientTimeStamp, float DeltaSeconds, uint8 Flags, const FVector& NewAcceleration)
{
	const auto* ToyCharacter = Cast<ATBCharacter>(CharacterOwner);
	if (ToyCharacter && ToyCharacter->IsPhysicsLocked())
	{
		StopMovementImmediately();
		DisableMovement();
		return;
	}
	if (ToyCharacter && ToyCharacter->IsGazeFrozen())
	{
		// 凍結でジャンプ入力は捨てるが、押し続けているダッシュ入力は復帰後へ保持する。
		// A frozen toy may release an established hold, but cannot begin a new one.
		const bool KeepFall = ToyCharacter->TBPS() && ToyCharacter->TBPS()->Team == ETBTeam::Toy &&
		    CharacterOwner->bIsCrouched && bWantsToCrouch;
		const uint8 FrozenFlags = (Flags & FSavedMove_Character::FLAG_Custom_0) |
		    (KeepFall ? Flags & FSavedMove_Character::FLAG_WantsToCrouch : 0);
		Super::MoveAutonomous(ClientTimeStamp, DeltaSeconds, FrozenFlags, FVector::ZeroVector);
		return;
	}
	const bool StartsToyFall = ToyCharacter && ToyCharacter->TBPS() && ToyCharacter->TBPS()->Team == ETBTeam::Toy &&
	    (Flags & FSavedMove_Character::FLAG_WantsToCrouch) != 0;
	if (ToyCharacter && (ToyCharacter->IsToyFallen() || StartsToyFall))
	{
		// Super checks jump before PerformMovement, so reject it even on the first fall packet.
		// Keep the held crouch flag (including release), but discard jump and horizontal movement.
		Super::MoveAutonomous(ClientTimeStamp, DeltaSeconds, Flags & ~FSavedMove_Character::FLAG_JumpPressed,
		    FVector::ZeroVector);
		return;
	}
	Super::MoveAutonomous(ClientTimeStamp, DeltaSeconds, Flags, NewAcceleration);
}
