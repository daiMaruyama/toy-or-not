// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBCharacterCamera.h"
#include "TBCharacter.h"
#include "Core/TBController.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBGameState.h"
#include "GamePlay/Items/TBEscapeVehicle.h"
#include "GamePlay/TBRuleMath.h"
#include "Data/TBCinematicShots.h"
#include "Data/TBRuleData.h"
#include "Data/TBCharacterData.h"
#include "Camera/CameraComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "Engine/World.h"

bool FTBCharacterCamera::UpdateCarryCamera()
{
	if (!Owner.IsLocallyControlled())
	{
		return false;
	}
	ATBCharacter* NewCarrier = IsValid(Owner.Carrier) ? Owner.Carrier.Get() : nullptr;
	const bool bCarried = NewCarrier != nullptr;
	if (bCarried == bCarryView && NewCarrier == CarryViewCarrier.Get())
	{
		return false;
	}
	// 掴まれた・降ろされた・運ぶ人が替わった、のいずれも直前の視点からつなぐ。
	const auto& CarryView = TB::CharacterData().CarryCamera;
	CarryBlendDuration = bCarried ? CarryView.BlendTime : CarryView.ReleaseBlendTime;
	CarryBlendFrom = LastView;
	CarryBlendStarted = bHasLastView && CarryBlendDuration > 0 ? Owner.GetWorld()->GetTimeSeconds() : -1;
	AController* PlayerController = Owner.GetController();
	if (bCarried)
	{
		// 運ぶ人が入れ替わった場合も付け直す。視点はそのまま引き継ぐ。
		Owner.CarryCameraArm->AttachToComponent(NewCarrier->GetMesh(),
		                                  FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		// 掴まれる前に見ていた方角を保ち、以降はマウス左右だけで回り込む。
		if (!bCarryView && PlayerController)
		{
			PlayerController->SetControlRotation(
			    FRotator(CarryView.ViewPitch, PlayerController->GetControlRotation().Yaw, 0));
		}
	}
	else
	{
		// 見ていた方向のまま、水平に戻して一人称へ。
		if (PlayerController)
		{
			PlayerController->SetControlRotation(FRotator(0, PlayerController->GetControlRotation().Yaw, 0));
		}
		Owner.CarryCameraArm->AttachToComponent(Owner.GetRootComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	}
	CarryViewCarrier = NewCarrier;
	if (bCarried == bCarryView)
	{
		return false;
	}
	bCarryView = bCarried;
	Owner.Camera->SetActive(!bCarried);
	Owner.CarryCamera->SetActive(bCarried);
	// 抱えられている自分も画面に入れる。
	Owner.Body->SetOwnerNoSee(!bCarried);
	Owner.GetMesh()->SetOwnerNoSee(!bCarried);
	return true;
}

bool FTBCharacterCamera::IsBlendingCarryView() const
{
	return CarryBlendStarted >= 0 && Owner.GetWorld()->GetTimeSeconds() - CarryBlendStarted < CarryBlendDuration;
}

void FTBCharacterCamera::ApplyGameplayView(float DeltaTime, FMinimalViewInfo& OutResult)
{
	DrivingCameraVehicle.Reset();
	ApplyViewEffects(DeltaTime, OutResult);
	SmoothMovement(DeltaTime, OutResult);
	// 倒れる・起きる間は、体の傾きに合わせて真上（うつ伏せなら真下）へ回す。立っているときの向きはコントローラーに残す。
	if (const float Fall = Owner.GetFallenAlpha(); Fall > 0.f)
	{
		const FQuat Fallen = FRotator(Owner.GetFallenViewPitch(), Owner.GetControlRotation().Yaw, 0.f).Quaternion();
		OutResult.Rotation = FQuat::Slerp(OutResult.Rotation.Quaternion(), Fallen, FMath::SmoothStep(0.f, 1.f, Fall)).Rotator();
	}
}

void FTBCharacterCamera::RememberGameplayView(const FMinimalViewInfo& View)
{
	LastView = View;
	bHasLastView = true;
}

void FTBCharacterCamera::ApplyDrivingView(float DeltaTime, FMinimalViewInfo& OutResult)
{
	const float CarScale = FMath::Max(.01f, float(Owner.EscapeVehicle->GetActorScale3D().GetAbsMin()));
	const FVector BodyCentre = Owner.EscapeVehicle->Mesh->Bounds.Origin;
	const FRotator View(-16.f, Owner.EscapeVehicle->GetActorRotation().Yaw - 22.f, 0.f);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(TBEscapeVehicleCamera), false, &Owner);
	Query.AddIgnoredActor(Owner.EscapeVehicle);
	// Give the sightline some width so thin chair legs cannot fill the foreground.
	const FCollisionShape Probe = FCollisionShape::MakeSphere(8.f);
	// Keep the original chase distance even on stages that scale down the toy car.
	const FVector Focus = Owner.EscapeVehicle->GetActorLocation() + FVector::UpVector * 45.f;
	const FVector Desired = Focus - View.Vector() * 250.f;
	FHitResult Hit;
	const bool bHit = Owner.GetWorld()->SweepSingleByChannel(Hit, BodyCentre, Desired, FQuat::Identity, ECC_Camera, Probe, Query);
	const FVector Origin = Owner.EscapeVehicle->GetActorLocation();
	const bool bCameraCut = DrivingCameraVehicle.Get() != Owner.EscapeVehicle ||
		FVector::DistSquared(Origin, LastDrivingCameraOrigin) > FMath::Square(500.);
	DrivingCameraVehicle = Owner.EscapeVehicle;
	LastDrivingCameraOrigin = Origin;
	if (bCameraCut || bHit == bDrivingCameraBlocked)
	{
		bDrivingCameraBlocked = bHit;
		DrivingCameraSwitchTime = 0.f;
	}
	else
	{
		DrivingCameraSwitchTime += FMath::Max(DeltaTime, 0.f);
		if (DrivingCameraSwitchTime >= (bHit ? .05f : .12f))
		{
			bDrivingCameraBlocked = bHit;
			DrivingCameraSwitchTime = 0.f;
		}
	}
	FVector Target = Desired;
	float TargetAimBlend = 1.f;
	if (bHit && bDrivingCameraBlocked)
	{
		// A wall behind the bumper leaves room above it. Keep the whole vehicle in frame
		// as the arm retracts, and test the elevated sightline against shelves and ceilings.
		const float Extension = Hit.Time;
		const double HalfFov = FMath::DegreesToRadians(OutResult.FOV * .5);
		const double HalfVerticalFov = FMath::Atan(FMath::Tan(HalfFov) / FMath::Max(16.f / 9.f, OutResult.AspectRatio));
		const FVector LocalExtent = Owner.EscapeVehicle->Mesh->CalcLocalBounds().BoxExtent;
		const double BodyRadius = (LocalExtent * Owner.EscapeVehicle->Mesh->GetComponentScale()).Size();
		const double FramingDistance = BodyRadius * 1.2 / FMath::Sin(HalfVerticalFov);
		const double RearDistanceSq = FVector::DistSquared2D(Hit.Location, BodyCentre);
		FVector Raised = Hit.Location;
		Raised.Z = FMath::Max(Raised.Z, BodyCentre.Z + FMath::Sqrt(FMath::Max(0., FMath::Square(FramingDistance) - RearDistanceSq)));
		Target = Owner.GetWorld()->SweepSingleByChannel(Hit, BodyCentre, Raised, FQuat::Identity, ECC_Camera, Probe, Query)
		    ? Hit.Location : Raised;
		TargetAimBlend = Extension * Extension;
	}
	// Filter only the collision correction in car space, so steering stays responsive.
	if (bHit == bDrivingCameraBlocked)
	{
		const float Alpha = bCameraCut ? 1.f : 1.f - FMath::Exp(-FMath::Max(0.f, DeltaTime) * (bHit ? 8.f : 5.f));
		DrivingCameraOffset = FMath::Lerp(DrivingCameraOffset, View.UnrotateVector(Target - Desired), Alpha);
		DrivingCameraAimBlend = FMath::Lerp(DrivingCameraAimBlend, TargetAimBlend, Alpha);
	}
	OutResult.Location = Desired + View.RotateVector(DrivingCameraOffset);
	const FVector Aim = FMath::Lerp(BodyCentre, Focus, DrivingCameraAimBlend) - OutResult.Location;
	OutResult.Rotation = Aim.IsNearlyZero() ? View : Aim.Rotation();
	OutResult.PerspectiveNearClipPlane = 2.f * CarScale;
}

void FTBCharacterCamera::ApplyCelebrationView(FMinimalViewInfo& OutResult)
{
	DrivingCameraVehicle.Reset();
	const FVector Focus = Owner.GetActorLocation() + FVector(0, 0, Owner.BaseEyeHeight * .5f);
	const auto* Match = TB::GS(Owner.GetWorld());
	if (Match && Match->ResultStyle == ETBResultStyle::MomArrival)
	{
		// 玄関と反対向きに撮影。少人数なら中央、両端では本人と隣のおもちゃを収める。
		const double Slot = Owner.GetActorLocation().Y - Match->ResultShot.GetLocation().Y;
		OutResult.Location = Owner.GetActorLocation() + FVector(84, -FMath::Clamp(Slot, -19.5, 19.5), 14);
		OutResult.Rotation = FRotator(-8, 180, 0);
		OutResult.FOV = 61.f;
		return;
	}
	const bool bAfterBook = Match && Match->ResultStyle == ETBResultStyle::PictureBook;
	const FRotator View = bAfterBook
	    ? FRotator(TB::BookShot::EmotePitch, Owner.GetActorRotation().Yaw + TB::BookShot::EmoteYawOffset, 0.f)
	    : Owner.GetBaseAimRotation();
	float Distance = Owner.IsHuman() ? 240.f : 130.f;
	if (bAfterBook)
	{
		using namespace TB::BookShot;
		const float RevealAt = ATBGameState::BookSeconds();
		Distance *= FMath::Lerp(.8f, 1.f, FMath::SmoothStep(RevealAt, RevealAt + EmotePullSeconds, float(Match->ResultElapsed())));
	}
	const FVector Desired = Focus - View.Vector() * Distance;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(TBCelebrationCamera), false, &Owner);
	if (Owner.HumanVisual->GetChildActor()) Query.AddIgnoredActor(Owner.HumanVisual->GetChildActor());
	FHitResult Hit;
	Owner.GetWorld()->SweepSingleByChannel(Hit, Focus, Desired, FQuat::Identity, ECC_Camera,
	    FCollisionShape::MakeSphere(8.f), Query);
	OutResult.Location = Hit.bBlockingHit ? Hit.Location : Desired;
	OutResult.Rotation = View;
}

void FTBCharacterCamera::ApplyViewEffects(float DeltaTime, FMinimalViewInfo& OutResult)
{
	// カメラの画面比（BeginPlay で基準の画面比にしてある）より横長の画面は、左右に黒帯を出して見えすぎを防ぐ。
	// 1366×768 など、ほぼ同じ比率の画面に細い黒帯が出ないよう、1% までの差は許す。
	const auto* Player = Cast<ATBController>(Owner.GetController());
	if (Player && Player->ViewAspect > OutResult.AspectRatio * 1.01f)
	{
		OutResult.bConstrainAspectRatio = true;
	}
	// 凝視中は視野を寄せる。揺らさず、なめらかに寄って戻る。運ばれている間（運搬カメラ）は変えない。
	const auto& Gaze = TB::Rules().Gaze;
	GazeZoom = TBRuleMath::AdvanceZoom(GazeZoom, Owner.IsGazing() && !Owner.Carrier, DeltaTime, Gaze.ZoomSeconds);
	if (GazeZoom > 0.f)
	{
		OutResult.FOV = FMath::Lerp(OutResult.FOV, Gaze.FieldOfView, FMath::SmoothStep(0.f, 1.f, GazeZoom));
	}
	// 止まった本人の視点は淡いモノクロへ移る。試合が終われば通常色に戻す。
	const auto* Match = TB::GS(Owner.GetWorld());
	const bool bFrozenView = Owner.IsGazeFrozen() && Match && Match->Phase == ETBPhase::Playing;
	FrozenViewBlend = TBRuleMath::AdvanceShade(FrozenViewBlend, bFrozenView ? 1.f : 0.f, DeltaTime, .2f, .4f);
	if (FrozenViewBlend > 0.f)
	{
		const float Saturation = FMath::Lerp(1.f, Gaze.FrozenSaturation, FrozenViewBlend);
		OutResult.PostProcessSettings.bOverride_ColorSaturation = true;
		OutResult.PostProcessSettings.ColorSaturation = FVector4(Saturation, Saturation, Saturation, 1.f);
		OutResult.PostProcessSettings.bOverride_SceneColorTint = true;
		OutResult.PostProcessSettings.SceneColorTint =
		    FMath::Lerp(FLinearColor::White, Gaze.FrozenTint, FrozenViewBlend);
		OutResult.PostProcessSettings.bOverride_VignetteIntensity = true;
		OutResult.PostProcessSettings.VignetteIntensity =
		    FMath::Lerp(OutResult.PostProcessSettings.VignetteIntensity, .52f, FrozenViewBlend);
	}
}

void FTBCharacterCamera::SmoothMovement(float DeltaTime, FMinimalViewInfo& OutResult)
{
	// 箱への収納など瞬間移動を伴う切替はつながず、壁越しに視点が流れるのを防ぐ。降ろす位置は1m程度。
	const FVector ActorLocation = Owner.GetActorLocation();
	const bool bTeleported =
	    bHasLastView && FVector::DistSquared(ActorLocation, LastActorLocation) > FMath::Square(300.f);
	if (bTeleported)
	{
		CarryBlendStarted = -1;
	}
	// 段差の上り下りで目線が一気に跳ねて酔わないよう、速度では説明できない高さの変化（段差でのワープ）だけ少し遅らせる。
	// 高い段差は一瞬空中扱いを挟むので、地面にいるかでは判定しない。ジャンプや落下は速度どおりなので遅らせない。
	// 運ばれている間と降ろされた直後（手元から落下位置へのワープ）は比べない。しゃがみの切替で体が上下した分も数えない。
	const bool bCompareStep = bHasLastView && !bTeleported && !Owner.Carrier && !bLastViewCarried;
	const float StepZ = bCompareStep && Owner.bIsCrouched == bLastViewCrouched
	                        ? ActorLocation.Z - LastActorLocation.Z - Owner.GetVelocity().Z * DeltaTime
	                        : 0.f;
	const auto& Feel = TB::CharacterData();
	StepOffset = bCompareStep ? TBRuleMath::SmoothStepOffset(StepOffset, StepZ, DeltaTime, Feel.View.StepSmoothSpeed,
	                                                         Feel.View.StepSmoothMax)
	                          : 0.f;
	OutResult.Location.Z += StepOffset;
	LastActorLocation = ActorLocation;
	bLastViewCarried = Owner.Carrier != nullptr;
	bLastViewCrouched = Owner.bIsCrouched;
	const double Elapsed = Owner.GetWorld()->GetTimeSeconds() - CarryBlendStarted;
	if (CarryBlendStarted >= 0 && Elapsed < CarryBlendDuration)
	{
		const float Alpha = UKismetMathLibrary::Ease(0.f, 1.f, Elapsed / CarryBlendDuration, Feel.CarryCamera.BlendEase,
		                                             Feel.CarryCamera.BlendExp);
		OutResult.Location = FMath::Lerp(CarryBlendFrom.Location, OutResult.Location, Alpha);
		OutResult.Rotation =
		    FQuat::Slerp(CarryBlendFrom.Rotation.Quaternion(), OutResult.Rotation.Quaternion(), Alpha).Rotator();
		OutResult.FOV = FMath::Lerp(CarryBlendFrom.FOV, OutResult.FOV, Alpha);
	}
}
