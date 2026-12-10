// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Character/TBCharacter.h"
#include "Character/TBMovement.h"
#include "Character/TBToyCharacter.h"
#include "Character/TBToyPresentation.h"
#include "Character/TBToyCarVisual.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Data/TBCharacterData.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/PlayerController.h"

namespace
{
UStaticMeshComponent* MakeHand(ATBCharacter* Owner, FName Name)
{
	auto* Mesh = NewObject<UStaticMeshComponent>(Owner, Name);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	// These camera-local parts occupy more pixels than their world bounds suggest.
	Mesh->StreamingDistanceMultiplier = 2.f;
	Mesh->SetOnlyOwnerSee(true);
	Mesh->SetHiddenInSceneCapture(true);
	Mesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	Mesh->SetVisibility(false);
	Mesh->RegisterComponent();
	return Mesh;
}

void GesturePose(const FTBEmoteSample& Sample, bool bRight, FVector& P, FRotator& R)
{
	const float Side = bRight ? 1.f : -1.f;
	const float Beat = 2.f * PI * Sample.Progress;
	const float Wave = FMath::Sin(Beat * 3.f);
	switch (Sample.Kind)
	{
	case ETBEmoteKind::Wave:
		if (bRight)
		{
			P += FVector(-1, 1.4f * Wave, 4.2f);
			R += FRotator(9.f, 8.f * Wave, -18.f + 12.f * Wave);
		}
		break;
	case ETBEmoteKind::Cheer:
		P += FVector(0, Side * 1.5f, 3.4f + 1.1f * Wave);
		R.Pitch += 10.f + 3.f * Wave;
		break;
	case ETBEmoteKind::Dance:
		P += FVector(Side * 1.4f * Wave, 1.8f * Wave, Side * 1.8f * Wave);
		R.Roll += 8.f * Wave;
		break;
	case ETBEmoteKind::WildDance:
		P += FVector(Side * 2.4f * FMath::Cos(Beat * 5.f), 1.8f * Wave, Side * 2.8f * FMath::Sin(Beat * 5.f));
		R.Yaw += Side * 12.f * Wave;
		break;
	case ETBEmoteKind::Surprise:
		P += FVector(-3, Side * 2.2f, 3.4f);
		R.Roll += Side * 14.f;
		break;
	case ETBEmoteKind::HairDisappear:
		P += FVector(-1.8f, -Side * .8f, bRight ? 4.8f : 1.f);
		R.Pitch += bRight ? 13.f : 3.f;
		break;
	default: break;
	}
}
}

void ATBCharacter::HideFirstPersonHands()
{
	if (HandViewMesh && HandViewMesh->IsVisible()) HandViewMesh->SetVisibility(false);
	if (RightHandViewMesh && RightHandViewMesh->IsVisible()) RightHandViewMesh->SetVisibility(false);
	HandMotion.bInitialized = false;
}

void ATBCharacter::StartHandAction(EHandAction Action)
{
	if (!IsLocallyControlled()) return;
	HandAction = Action;
	HandActionStart = GetWorld()->GetTimeSeconds();
}

void ATBCharacter::UpdateFirstPersonHands(FMinimalViewInfo& View, float DeltaTime)
{
	const auto* PC = Cast<APlayerController>(GetController());
	const auto* Info = TBPS();
	const auto* Match = TB::GS(GetWorld());
	const bool bCarryTransition = CarryBlendStarted >= 0 &&
	    GetWorld()->GetTimeSeconds() - CarryBlendStarted < CarryBlendDuration;
	if (!PC || !PC->IsLocalPlayerController() || PC->GetPawn() != this || !Info || !Match ||
	    Match->Phase != ETBPhase::Playing || Match->IsIgniting() || Match->bTravelPending ||
	    Carrier || bCarryView || bCarryTransition ||
	    (Info->Team == ETBTeam::Toy && Info->ToyState != ETBToyState::Free))
	{
		HideFirstPersonHands();
		return;
	}
	UClass* Look = nullptr;
	if (Info->Team == ETBTeam::Human && !Match->IsPreparing()) Look = HumanVisual->GetChildActorClass();
	else if (Info->Team == ETBTeam::Toy)
	{
		if (const auto* Toy = Cast<ATBToyCharacter>(this)) Look = Toy->ToyVisual->GetChildActorClass();
	}
	if (!Look)
	{
		HideFirstPersonHands();
		return;
	}
	const bool bLookChanged = HandLook.Get() != Look;
	const FTBFirstPersonHands* Entry = nullptr;
	// Keep appearance lookup off the gameplay hot path, but reflect edits to the data asset in PIE.
	if (bLookChanged || GetWorld()->WorldType == EWorldType::PIE)
	{
		const auto& Data = TB::CharacterData();
		Entry = Data.FirstPersonHands.Find(TSoftClassPtr<AActor>(Look));
		if (Entry)
		{
			HandCameraOffset = Entry->CameraOffset;
			HandTuning = Entry->bOverrideHandTuning ? Entry->HandTuning : Data.DefaultHandTuning;
		}
	}
	if (bLookChanged)
	{
		HideFirstPersonHands();
		HandLook = Look;
		if (HandViewMesh) HandViewMesh->SetStaticMesh(nullptr);
		if (RightHandViewMesh) RightHandViewMesh->SetStaticMesh(nullptr);
		if (!Entry || Entry->Mesh.IsNull()) return;
		if (!HandViewMesh) HandViewMesh = MakeHand(this, TEXT("FirstPersonHands"));
		if (!Entry->RightMesh.IsNull() && !RightHandViewMesh) RightHandViewMesh = MakeHand(this, TEXT("FirstPersonRightHand"));
		auto Apply = [this, Requested = HandLook, Left = Entry->Mesh, Right = Entry->RightMesh]()
		{
			if (HandLook != Requested || !HandViewMesh) return;
			HandViewMesh->SetStaticMesh(Left.Get());
			if (RightHandViewMesh) RightHandViewMesh->SetStaticMesh(Right.Get());
		};
		TArray<FSoftObjectPath> Pending;
		if (!Entry->Mesh.Get()) Pending.Add(Entry->Mesh.ToSoftObjectPath());
		if (!Entry->RightMesh.IsNull() && !Entry->RightMesh.Get()) Pending.Add(Entry->RightMesh.ToSoftObjectPath());
		if (Pending.IsEmpty()) Apply();
		else UAssetManager::GetStreamableManager().RequestAsyncLoad(Pending, FStreamableDelegate::CreateWeakLambda(this, Apply));
	}
	if (!HandViewMesh || !HandViewMesh->GetStaticMesh()) return;
	View.bUseFirstPersonParameters = true;
	View.FirstPersonFOV = 80.f;
	View.FirstPersonScale = Info->Team == ETBTeam::Toy ? .12f : .23f;
	AnimateFirstPersonHands(View, DeltaTime, Look->IsChildOf(ATBToyCarVisual::StaticClass()));
}

void ATBCharacter::AnimateFirstPersonHands(FMinimalViewInfo& View, float DeltaTime, bool bRigid)
{
	auto& Motion = HandMotion;
	const bool bFirst = !Motion.bInitialized;
	if (bFirst)
	{
		Motion = {};
		Motion.LastView = View.Rotation;
		Motion.bInitialized = true;
	}
	const bool bAdvance = Motion.Frame != GFrameCounter;
	const float Dt = bAdvance ? FMath::Clamp(DeltaTime, 0.f, .1f) : 0.f;
	Motion.Frame = GFrameCounter;
	const float Blend = bFirst ? 1.f : 1.f - FMath::Exp(-13.f * Dt);
	const auto* Move = CastChecked<UTBMovement>(GetCharacterMovement());
	const FVector Local = FRotator(0, View.Rotation.Yaw, 0).UnrotateVector(GetVelocity());
	const bool bGround = Move->IsMovingOnGround();
	const bool bFrozen = IsGazeFrozen();
	const float Speed = FMath::Max(Move->GetMaxSpeed(), 1.f);
	const float Walking = bGround && !IsMovementLocked() ? FMath::Clamp(float(Local.Size2D()) / Speed, 0.f, 1.f) : 0.f;
	Motion.Stride = FMath::Lerp(Motion.Stride, Walking, Blend);
	Motion.Run = FMath::Lerp(Motion.Run, !IsHuman() && Move->bWantsToSprint ? Walking : 0.f, Blend);
	Motion.Phase = FMath::Fmod(Motion.Phase + Dt * Motion.Stride * (bIsCrouched ? 6.f : 9.f + 4.f * Motion.Run), 2.f * PI);
	if (bAdvance)
	{
		if (Motion.bAirborne && bGround) Motion.Landing = FMath::Clamp(Motion.FallSpeed / 420.f, 0.f, 1.f);
		Motion.bAirborne = Move->IsFalling();
		Motion.FallSpeed = Motion.bAirborne ? FMath::Max(Motion.FallSpeed, float(-Local.Z)) : 0.f;
		Motion.Landing *= FMath::Exp(-9.f * Dt);
		const FRotator Turn = (View.Rotation - Motion.LastView).GetNormalized();
		const float Scale = Dt > .001f && !bFirst ? .008f / Dt : 0.f;
		const FVector2D Lag(FMath::Clamp(Turn.Yaw * Scale, -2.f, 2.f), FMath::Clamp(Turn.Pitch * Scale, -1.5f, 1.5f));
		Motion.LookLag = FMath::Lerp(Motion.LookLag, Lag, Blend);
		Motion.LastView = View.Rotation;
	}
	const float Air = Motion.bAirborne ? FMath::Clamp(float(Local.Z) / FMath::Max(1.f, Move->JumpZVelocity), -1.f, 1.f) : 0.f;
	const float Strafe = FMath::Clamp(float(Local.Y) / Speed, -1.f, 1.f) * Motion.Stride;
	const float Forward = FMath::Clamp(float(Local.X) / Speed, -1.f, 1.f);
	const float Breath = bFrozen ? 0.f : FMath::Sin(float(GetWorld()->GetTimeSeconds()) * 1.9f) * .24f;
	const float Pulse = FMath::Sin(PI * FMath::Clamp(float(GetWorld()->GetTimeSeconds() - HandActionStart) / .36f, 0.f, 1.f));
	FTBEmoteSample Gesture;
	GetEmoteSample(Gesture);
	const bool bPair = RightHandViewMesh && RightHandViewMesh->GetStaticMesh();
	const FTransform CameraSpace(View.Rotation, View.Location);
	FVector Contacts[2];
	const bool bHolding = HasCarriedToy();
	const bool bGrip = bHolding && TBToyPresentation::CarryContacts(this, Contacts[0], Contacts[1]);
	Motion.GripBlend = bGrip ? FMath::Lerp(Motion.GripBlend, 1.f, Blend) : 0.f;
	// Use world depth for the grip so the doll's body can occlude the far fingers.
	View.FirstPersonScale = FMath::Lerp(View.FirstPersonScale, 1.f, Motion.GripBlend);
	View.FirstPersonFOV = FMath::Lerp(View.FirstPersonFOV, View.FOV, Motion.GripBlend);
	if (bGrip && FVector::DotProduct(Contacts[1] - Contacts[0], GetActorRightVector()) < 0.f) Swap(Contacts[0], Contacts[1]);
	const float Reach = bLocalHoldingInteract || bRescuing || ItemProgress > 0.f ? 1.f : 0.f;
	for (int32 Index = 0; Index < (bPair ? 2 : 1); ++Index)
	{
		auto* Part = Index == 0 ? HandViewMesh.Get() : RightHandViewMesh.Get();
		const float Side = Index == 0 ? -1.f : 1.f;
		const float Step = FMath::Sin(Motion.Phase) * Motion.Stride * Side;
		const float Bob = FMath::Cos(Motion.Phase * 2.f) * Motion.Stride;
		FVector Position(0, -Motion.LookLag.X, Breath - Motion.LookLag.Y);
		FRotator Rotation = FRotator::ZeroRotator;
		if (bRigid)
		{
			// The two front wheels share one mesh and follow the chassis.
			Position += FVector(-Motion.Run, -.8f * Strafe, .3f * Bob - .8f * Motion.Landing);
			Rotation = FRotator(1.5f * Air - 1.8f * Motion.Landing + Forward * Motion.Run, 0, -2.f * Strafe);
		}
		else
		{
			const float Swing = bIsCrouched ? .55f * HandTuning.WalkSwing : FMath::Lerp(HandTuning.WalkSwing, HandTuning.SprintSwing, Motion.Run);
			Position += FVector(Step * 1.8f * Swing * Forward, Side * HandTuning.HandSpread - Strafe, -2.2f + .65f * Bob + Step * .65f * Swing);
			Position.Z += 1.4f * Air - 2.6f * Motion.Landing - (bIsCrouched ? 1.2f : 0.f) - 2.f * GazeZoom;
			Rotation += FRotator(3.f * Step * Swing + 3.f * Air - 4.f * Motion.Landing, -2.f * Strafe, Side * Motion.Run * 4.f);
			if (HasCarriedToy() || StoreStarted >= 0)
			{
				Position += FVector(2, -Side * 1.8f, 1.2f);
				Rotation.Roll -= Side * 9.f;
			}
			if (bFrozen) Position.Z -= 1.6f;
		}
		if (IsToyFallen())
		{
			Position += FVector(-1.5, bRigid ? 0.f : Side * 2.5f, -1.8f);
			Rotation.Roll += bRigid ? 4.f : Side * 14.f;
		}
		const float ActionScale = bRigid ? .35f : 1.f;
		if (Index == 1 || !bPair)
		{
			Position += FVector(2.1, -.7, .8) * Reach * ActionScale;
		}
		FVector Accent = FVector::ZeroVector;
		switch (HandAction)
		{
		case EHandAction::Reach: if (Index == 1 || !bPair) Accent = FVector(3, -1, 1.2); break;
		case EHandAction::Release: Accent = FVector(2, Side * 1.5, -1.5); break;
		case EHandAction::Push: Accent = FVector(5, -Side * .8, 1.5); break;
		case EHandAction::Taunt: Accent = FVector(-1, Side * .8, 2.5); break;
		default: break;
		}
		Position += Accent * (ActionScale * Pulse);
		const float Weight = Gesture.Weight * (bRigid ? .33f : 1.f);
		if (Weight > 0.f)
		{
			FVector GesturePosition = FVector::ZeroVector;
			FRotator GestureRotation = FRotator::ZeroRotator;
			GesturePose(Gesture, bRigid || Index == 1, GesturePosition, GestureRotation);
			GesturePosition.Z *= HandTuning.EmoteHeightScale;
			Position += GesturePosition * Weight;
			Rotation += GestureRotation * Weight;
		}
		const bool bGestureHand = Gesture.Kind != ETBEmoteKind::Wave || Index == 1 || !bPair;
		const float Gait = bRigid ? Motion.Stride : FMath::Clamp(1.2f * Step, 0.f, 1.f);
		float Show = FMath::Max(Gait, bGestureHand ? Gesture.Weight : 0.f);
		Show = FMath::Max(Show, Accent.IsNearlyZero() ? 0.f : Pulse);
		Show = FMath::Max(Show, Index == 1 || !bPair ? Reach : 0.f);
		Show = FMath::Max(Show, Motion.bAirborne ? .8f : Motion.Landing);
		if (bHolding) Show = 1.f;
		auto& Exposure = Motion.Exposure[Index];
		Exposure = FMath::Lerp(Exposure, Show, bFirst ? 1.f : 1.f - FMath::Exp(-24.f * Dt));
		// Below the bottom edge at rest. The positive half of each stride brings one wrist up.
		Position.Z -= (bRigid ? 9.f : 19.f) * (1.f - Exposure);
		Position.Z += (bRigid ? 1.3f : 2.f) * Exposure + (bRigid ? .6f : 3.2f) * HandTuning.StepLiftScale * Gait;
		Motion.Translation[Index] = FMath::Lerp(Motion.Translation[Index], Position, Blend);
		Motion.Rotation[Index] = FMath::Lerp(Motion.Rotation[Index], Rotation, Blend);
		// Rotate about the wrist, so the gesture stays within its side of the screen.
		const FVector Pivot = bPair ? FVector(23, Side * 20, -19) : FVector(32, 0, -10);
		const FQuat Q = Motion.Rotation[Index].Quaternion();
		FTransform Pose = FTransform(Q, Motion.Translation[Index] + Pivot - Q.RotateVector(Pivot)) * HandCameraOffset;
		if (bGrip)
		{
			// The inner finger pad touches the socket. The palm and wrist stay outside the silhouette.
			const FVector Pad(42.f, Side * 12.f, -9.f);
			const FRotator& Grip = HandTuning.GripRotation;
			const FQuat Cradle = FRotator(Grip.Pitch, GetActorRotation().Yaw + Side * Grip.Yaw, Side * Grip.Roll).Quaternion();
			// Keep the cropped forearms extending past the lower edge when looking down at the toy.
			const FVector GripScale(1.04, .72, .90);
			const FVector Contact = Contacts[Index] + GetActorRightVector() * Side * .6f - FVector::UpVector * .8f;
			const FTransform GripWorld(Cradle, Contact - Cradle.RotateVector(Pad * GripScale), GripScale);
			Pose.BlendWith(GripWorld.GetRelativeTransform(CameraSpace), Motion.GripBlend);
		}
		const bool bVisible = Exposure > .025f;
		if (bVisible) Part->SetWorldTransform(Pose * CameraSpace);
		if (Part->IsVisible() != bVisible) Part->SetVisibility(bVisible);
	}
}
