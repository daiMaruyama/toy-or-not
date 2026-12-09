// Copyright (c) 2026 Mochilist. All Rights Reserved.
#include "GamePlay/TBEntranceCamera.h"
#include "GamePlay/TBHumanEntrance.h"
#include "Data/TBCinematicShots.h"
#include "Core/TBLobbySettings.h"
#include "Character/TBToyPresentation.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
void ConfigureShotMesh(UPrimitiveComponent& Part, USceneComponent* Root)
{
	Part.SetupAttachment(Root);
	Part.SetAbsolute(true, true, true);
	Part.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part.SetGenerateOverlapEvents(false);
	Part.SetOnlyOwnerSee(true);
	Part.SetLightingChannels(true, true, false);
	Part.SetCastShadow(false);
	Part.bAffectDynamicIndirectLighting = false;
	Part.bAffectDistanceFieldLighting = false;
	Part.bVisibleInRayTracing = false;
}

const FName BearThighs[] = {TEXT("thigh_L"), TEXT("thigh_R")};
const FName BearHead(TEXT("head"));

// ぬいぐるみの腕の縫い目は、メッシュに設定されたボーンの原点より内側にある。
// 胴体に対する腕の付け根を固定するため、腕の内側の頂点を回転の中心にする。
FTransform BearArmPose(const FTransform& Rest, const FQuat& Swing)
{
	const FVector Shoulder(.0749, Rest.GetLocation().Y > 0. ? .5328 : -.4218, 6.3497);
	return FTransform(Swing * Rest.GetRotation(),
	    Shoulder + Swing.RotateVector(Rest.GetLocation() - Shoulder), Rest.GetScale3D());
}

// 手のひらで戸板を受け止めてから、枠まで一気に押し込む。
// 最後まで押す勢いを保ち、枠の直前で減速させない。
float BearDoorClosure(float T)
{
	constexpr float Plant = .62f, Shove = .79f, Impact = .915f;
	const float Load = FMath::SmoothStep(Plant, Shove, T);
	const float Throw = FMath::Clamp((T - Shove) / (Impact - Shove), 0.f, 1.f);
	return .16f * Load + .84f * Throw * Throw;
}
}

ATBEntranceCamera::ATBEntranceCamera()
{
	bReplicates = false;
	Leaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MovingDoor"));
	ConfigureShotMesh(*Leaf, GetRootComponent());
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Mesh(TEXT("/Game/Characters/ToyCollectionRealistic/TeddyBear/SK_TeddyBear"));
	static ConstructorHelpers::FClassFinder<AActor> Duck(TEXT("/Game/Characters/Toys/BP_Duck_Realistic"));
	BearMesh = Mesh.Object;
	DuckVisualClass = Duck.Class;
	// 補助光は演出用メッシュだけを照らす。
	Fill = CreateDefaultSubobject<UPointLightComponent>(TEXT("DoorFill"));
	Fill->SetupAttachment(GetRootComponent());
	Fill->SetAbsolute(true,true,true);
	Fill->SetLightingChannels(false,true,false);
	Fill->SetIntensityUnits(ELightUnits::Candelas);
	Fill->SetIntensity(18.f);
	Fill->SetAttenuationRadius(230.f);
	Fill->SetCastShadows(false);
}

void ATBEntranceCamera::Stage(const ATBHumanEntrance& Entrance)
{
	const int32 StageId = TBLobbySettings::StageIndex(GetWorld());
	if (!Entrance.DoorLeaf || !Entrance.DoorLeaf->GetStaticMesh())
	{
		Fill->SetVisibility(false);
		return;
	}
	bPeekFromRightJamb = StageId == TBLobbySettings::DemoStageId;
	bResidential = TBLobbySettings::IsResidentialStage(StageId);
	bHatch = !Entrance.StairwellExtent.IsNearlyZero();
	Fill->SetVisibility(!bResidential && !bPeekFromRightJamb);
	FeaturedToy = bPeekFromRightJamb
	    ? static_cast<USkinnedMeshComponent*>(NewObject<USkeletalMeshComponent>(this))
	    : NewObject<UPoseableMeshComponent>(this);
	ConfigureShotMesh(*FeaturedToy, GetRootComponent());
	FeaturedToy->RegisterComponent();
	if (bPeekFromRightJamb)
	{
		Fill->SetVisibility(false);
		const auto* Duck = GetActorClassDefaultComponent<USkeletalMeshComponent>(DuckVisualClass);
		FeaturedToy->SetSkinnedAssetAndUpdate(Duck ? Duck->GetSkeletalMeshAsset() : nullptr);
		if (Duck)
		{
			for (int32 Index = 0; Index < Duck->GetNumMaterials(); ++Index)
				FeaturedToy->SetMaterial(Index, Duck->GetMaterial(Index));
			FeaturedToy->SetWorldScale3D(Duck->GetRelativeScale3D() * TBToyPresentation::SizeScale);
			FeaturedToy->SetForcedLOD(1);
			FeaturedToy->PrestreamTextures(TB::EntranceShot::PeekEnd + 1.f, true, 0);
		}
		FeaturedToy->SetLightingChannels(true, false, false);
		Leaf->SetLightingChannels(true, false, false);
		auto& Settings = GetCameraComponent()->PostProcessSettings;
		Settings.bOverride_AutoExposureBias = true;
		Settings.AutoExposureBias = 13.25f;
		Settings.bOverride_BloomIntensity = true;
		Settings.BloomIntensity = .15f;
		Settings.bOverride_MotionBlurAmount = true;
		Settings.MotionBlurAmount = 0.f;
		Settings.bOverride_DepthOfFieldFocalDistance = true;
		Settings.DepthOfFieldFocalDistance = 0.f;
	}
	const auto* Door = Entrance.DoorLeaf.Get();
	Closed = Entrance.ClosedDoorTransform * Entrance.Root->GetComponentTransform();
	Leaf->SetStaticMesh(Door->GetStaticMesh());
	for (int32 I = 0; I < Door->GetNumMaterials(); ++I) Leaf->SetMaterial(I, Door->GetMaterial(I));
	Original.Add(Entrance.DoorLeaf.Get());
	// ステージによっては、操作用の扉と同じ蝶番に装飾用の戸板がある。
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		auto* Part = It->GetStaticMeshComponent();
		if (!Part->GetStaticMesh() || !Part->GetComponentLocation().Equals(Closed.GetLocation(), 3.f)) continue;
		const FString Name = Part->GetStaticMesh()->GetName();
		if (Name.Contains(TEXT("Door")) && !Name.Contains(TEXT("Frame"))) Original.Add(Part);
	}
	// Demo+の扉は93cmのメッシュを120cmの開口に合わせてある。アヒルの位置には配置後の寸法を使う。
	const FVector MarkScale = bPeekFromRightJamb || bResidential ? Closed.GetScale3D() : FVector::OneVector;
	const FBox Bounds = Door->GetStaticMesh()->GetBoundingBox().TransformBy(FTransform(FQuat::Identity, FVector::ZeroVector, MarkScale));
	// 屋根裏のふたは開閉方向より蝶番に沿った辺の方が長い。
	const bool AlongY = !bHatch && Bounds.GetSize().Y >= Bounds.GetSize().X;
	DoorBase = Closed.GetLocation() + FVector::UpVector * (bResidential && !bHatch ? Bounds.Min.Z : 0.);
	HatchOpen = (Entrance.OpenDoorTransform * Entrance.Root->GetComponentTransform()).GetRotation();
	HatchHalfLength = Bounds.GetExtent().Y;
	Width = FMath::Max(20., AlongY ? Bounds.GetSize().Y : Bounds.GetSize().X);
	Along = Closed.TransformVectorNoScale(AlongY ? FVector(0,FMath::Sign(Bounds.GetCenter().Y),0) :
	    FVector(FMath::Sign(Bounds.GetCenter().X),0,0)).GetSafeNormal2D();
	Toward = FVector::CrossProduct(FVector::UpVector, Along);
	if (FVector::DotProduct(Toward, Entrance.ApproachStart->GetComponentLocation() - Closed.GetLocation()) < 0) Toward *= -1;
	Fill->SetWorldLocation(Closed.GetLocation() + Along * Width * .82 + Toward * 20. + FVector(0,0,69));
	if (!bPeekFromRightJamb) StageBear(Entrance);
}

void ATBEntranceCamera::StageBear(const ATBHumanEntrance& Entrance)
{
	FeaturedToy->SetWorldScale3D(FVector(3.35));
	auto& Bear = *CastChecked<UPoseableMeshComponent>(FeaturedToy);
	Bear.SetSkinnedAssetAndUpdate(BearMesh);
	// 蝶番に近い手を使い、ドアの隙間から顔が見える位置を保つ。
	if (bResidential && FVector::DotProduct(Toward.Rotation().RotateVector(FVector::RightVector), Along) > 0.)
		PawSide = -1.f;
	PawBone = PawSide > 0.f ? TEXT("arm_L") : TEXT("arm_R");
	FreeArmBone = PawSide > 0.f ? TEXT("arm_R") : TEXT("arm_L");
	RestArm = Bear.GetBoneTransformByName(PawBone, EBoneSpaces::ComponentSpace);
	RestFreeArm = Bear.GetBoneTransformByName(FreeArmBone, EBoneSpaces::ComponentSpace);
	RestHead = Bear.GetBoneTransformByName(BearHead, EBoneSpaces::ComponentSpace);
	{
		// ドアの向こうでクマが歩く床の高さを演出開始時に測る。
		const FVector Mark = bHatch ? DoorBase - Toward * (HatchHalfLength + 18.) + Along * (Width * .43f)
			: DoorBase + Along * (Width * .90f) - Toward * (Width * .55f);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(EntranceBearFloor), true, &Entrance);
		Query.AddIgnoredActor(this);
		const auto SurfaceZ = [&](const FVector& Point)
		{
			FHitResult Floor;
			return GetWorld()->LineTraceSingleByObjectType(Floor, Point + FVector(0,0,16), Point - FVector(0,0,45),
				FCollisionObjectQueryParams(ECC_WorldStatic), Query) ? Floor.ImpactPoint.Z : Point.Z;
		};
		// 階段の開口を囲む縁は床より高く、前足がその上に乗ることがある。
		double Support = SurfaceZ(Mark);
		if (bHatch) Support = FMath::Max(Support, SurfaceZ(Mark + Toward * 16.f));
		StandingZ = Support - BearMesh->GetImportedBounds().GetBox().Min.Z * Bear.GetComponentScale().Z + .5;
	}
	for (int32 Leg = 0; Leg < UE_ARRAY_COUNT(BearThighs); ++Leg)
		RestThighs[Leg] = Bear.GetBoneTransformByName(BearThighs[Leg], EBoneSpaces::ComponentSpace);
}

void ATBEntranceCamera::HideOriginalDoor(TSet<FPrimitiveComponentId>& Hidden) const
{
	for (const auto& Part : Original)
		if (Part.IsValid()) Hidden.Add(Part->GetPrimitiveSceneId());
}

// 腕は片側につきボーンが1本。身体を傾ける間は曲げ、押すときに伸ばす。
// クマの位置はポーズを反映した手のひらから逆算する。
FVector ATBEntranceCamera::PoseBearPush(float T, float Shut, float Engage)
{
	auto& Bear = *CastChecked<UPoseableMeshComponent>(FeaturedToy);
	const float Brace = FMath::SmoothStep(.52f, .75f, T) * (1.f - FMath::SmoothStep(.16f, .53f, Shut));
	const float FollowThrough = FMath::SmoothStep(.16f, .64f, Shut) * (1.f - FMath::SmoothStep(.70f, 1.f, Shut));
	const float Reach = Engage * (1.f - .20f * Brace);
	const float Notice = FMath::SmoothStep(.34f, .47f, T) * (1.f - FMath::SmoothStep(.50f, .61f, T));
	const auto RotateBone = [&](FName Bone, const FTransform& Rest, const FRotator& Offset)
	{
		FTransform Pose = Rest;
		Pose.SetRotation(Offset.Quaternion() * Rest.GetRotation());
		Bear.SetBoneTransformByName(Bone, Pose, EBoneSpaces::ComponentSpace);
	};
	RotateBone(BearHead, RestHead, FRotator(5.f * Notice - 10.f * Brace, PawSide * (14.f * Brace - 6.f * FollowThrough), PawSide * 6.f * Notice));
	const FRotator CounterSwing(17.f * Brace - 23.f * FollowThrough, 0.f, PawSide * 15.f * Brace);
	Bear.SetBoneTransformByName(FreeArmBone, BearArmPose(RestFreeArm, CounterSwing.Quaternion()), EBoneSpaces::ComponentSpace);

	const FVector RestDirection = FVector(0., .55 * PawSide, -.84).GetSafeNormal();
	const FVector ExtendedDirection = FVector(.65, .75 * PawSide, .12).GetSafeNormal();
	const FQuat Lift = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(RestDirection, ExtendedDirection), Reach);
	const FTransform Arm = BearArmPose(RestArm, Lift);
	Bear.SetBoneTransformByName(PawBone, Arm, EBoneSpaces::ComponentSpace);
	return (Arm.GetLocation() + Lift.RotateVector(RestDirection) * 2.4) * Bear.GetComponentScale();
}

// 身体は戸板の開いている側に置き、手は横から縁に近づける。
// 床のふたを下ろしても、クマの足は踊り場の高さに保つ。
void ATBEntranceCamera::PlaceBearAtEdge(const FVector& Edge, const FVector& Inward, const FVector& Paw, float Engage, float HideDistance)
{
	const FRotator GripFace(0., Inward.Rotation().Yaw - Paw.Rotation().Yaw, 0.);
	const FQuat Face = FQuat::Slerp(Toward.Rotation().Quaternion(), GripFace.Quaternion(), Engage);
	// 腕のボーンはぬいぐるみの手のひらより長い。
	// メッシュ上の手のひらを縁に合わせ、振り向く顔が当たらないようにする。
	const float PadOffset = bHatch ? FMath::Lerp(5.f, -3.f, Engage) : FMath::Lerp(4.5f, -4.f, Engage);
	FVector Feet = Edge - Face.RotateVector(Paw) - Inward * (PadOffset + HideDistance);
	Feet.Z = StandingZ;
	FeaturedToy->SetWorldLocationAndRotation(Feet, Face);
}

void ATBEntranceCamera::PoseBear(float T, float Peek, float Shut, const FQuat& Swing)
{
	auto& Bear = *CastChecked<UPoseableMeshComponent>(FeaturedToy);
	Bear.SetVisibility(T < 1.f);
	if (T >= 1.f) return;
	const float Reach = FMath::SmoothStep(.44f, .59f, T);
	const float Release = FMath::SmoothStep(.64f, .98f, Shut);
	const FVector Paw = PoseBearPush(T, Shut, Reach * (1.f - Release));

	const FVector Hinge = DoorBase;
	if (bResidential)
	{
		const FVector Radial = Swing.RotateVector(Along);
		const float Engage = Reach * (1.f - Release);
		const FVector Edge = Hinge + Radial * Width - Swing.RotateVector(Toward) * (4.f + 32.f * (1.f - Peek + Release));
		PlaceBearAtEdge(Edge, -Radial, Paw, Engage, 18.f * (1.f - Peek + Release));
		return;
	}
	const FVector Grip = Hinge + Swing.RotateVector(Along * (Width - 1.f) - Toward * 3.f)
	    + FVector::UpVector * 20.f;
	FRotator Face = (Toward - Along * (.55f * Reach)).Rotation();
	Face.Roll = -18.f * Peek * (1.f - Reach) + 9.f * Reach * (1.f - Release);
	const FVector PeekMark = Hinge + Along * (Width * .79f + (1.f - Peek) * 24.f) - Toward * (Width * .61f);
	const FVector PushMark = Grip - Face.RotateVector(Paw);
	const FVector BehindDoor = Hinge + Along * (Width * .82f) - Toward * 38.f;
	FVector Position = FMath::Lerp(FMath::Lerp(PeekMark, PushMark, Reach), BehindDoor, Release);
	Position.Z = FMath::Max(Position.Z, StandingZ);
	Bear.SetWorldLocationAndRotation(Position, Face);
}

void ATBEntranceCamera::StepBearFeet(float Seconds)
{
	auto& Bear = *CastChecked<UPoseableMeshComponent>(FeaturedToy);
	const FTransform Body = Bear.GetComponentTransform();
	const FVector Position = Body.GetLocation();
	FVector Delta = Position - LastStepPosition;
	Delta.Z = 0.;
	if (LastStepTime < 0.f || Seconds < LastStepTime || Seconds - LastStepTime > .2f)
	{
		WalkDistance = 0.;
		Delta = FVector::ZeroVector;
	}
	LastStepTime = Seconds;
	LastStepPosition = Position;
	// 接地中は胴体の移動を足の逆移動で相殺し、反対の足だけ持ち上げて次の一歩を踏む。
	// 停止中は最後に接地した位置を保つ。
	const double Distance = Delta.Size();
	if (Distance < UE_KINDA_SMALL_NUMBER && WalkDistance > 0.) return;
	constexpr double Stride = 9.;
	WalkDistance += Distance;
	for (int32 I = 0; I < UE_ARRAY_COUNT(BearThighs); ++I)
	{
		const double Phase = FMath::Frac(WalkDistance / Stride + .25 + I * .5);
		const double Swing = FMath::Clamp((Phase - .5) * 2., 0., 1.);
		const double AlongStep = Phase < .5 ? .25 - Phase : -.25 + .5 * FMath::SmoothStep(0., 1., Swing);
		const FVector Offset = Delta.GetSafeNormal() * (Stride * AlongStep) + FVector::UpVector * (2.2 * FMath::Sin(PI * Swing));
		FTransform Pose = RestThighs[I];
		Pose.AddToTranslation(Body.InverseTransformVector(Offset));
		Bear.SetBoneTransformByName(BearThighs[I], Pose, EBoneSpaces::ComponentSpace);
	}
}

void ATBEntranceCamera::PoseHatch(float T, float Open, float Peek, float Shut, float Push, FVector& Eye, FVector& Aim)
{
	// 最上段から、クマがふたの奥側を引き下ろす。
	// 階段に沿って撮り、側板が視界を遮らないようにする。
	const FQuat Rotation = FQuat::Slerp(Closed.GetRotation(), HatchOpen, .39f * Open);
	Leaf->SetWorldTransform(FTransform(Rotation, Closed.GetLocation(), Closed.GetScale3D()));
	Eye = Closed.GetLocation() + Along * (Width * FMath::Lerp(.51f, .81f, Push)) + Toward * FMath::Lerp(146.f, -82.f, Push)
	    + FVector::UpVector * FMath::Lerp(-83.f, 10.f, Push);
	Aim = Closed.GetLocation() + Along * (Width * .5f);
	FeaturedToy->SetVisibility(T < .96f);
	// 閉じたふたが画面を外れたら、広い構図から本人の視点へ移る。
	if (T >= 1.f) return;
	const FQuat Swing = Rotation * Closed.GetRotation().Inverse();
	const FVector FarEdge = Closed.GetLocation() - Toward * HatchHalfLength;
	const float Reach = FMath::SmoothStep(.43f, .60f, T);
	const float Tuck = FMath::SmoothStep(.34f, .75f, Shut);
	const float Engage = Reach * (1.f - Tuck);
	const FVector Paw = PoseBearPush(T, Shut, Engage);
	const FVector Rail = Swing.RotateVector(Along);
	// 手の高さでふたの縁を追い、最後の段に届く前に放す。
	const float Lever = FMath::Clamp((StandingZ + Paw.Z - FarEdge.Z + 2.) / FMath::Max(.1, Rail.Z), Width * .28, Width * .60);
	const FVector Grip = FarEdge + Rail * FMath::Lerp(Width * .39f, Lever, Engage);
	PlaceBearAtEdge(Grip, Toward, Paw, Engage, 23.f * (1.f - Peek + Tuck));
	Aim = FMath::Lerp(Aim, FeaturedToy->GetSocketLocation(TEXT("head")) - FVector(0,0,5), Push);
}

bool ATBEntranceCamera::Pose(float Seconds, FVector& Eye, FRotator& Look, float& FOV)
{
	using namespace TB::EntranceShot;
	if (!FeaturedToy)
	{
		FOV = CameraFOV;
		return false;
	}
	const float T = FMath::Clamp(Seconds / PeekEnd, 0.f, 1.f);
	const float Shut = bPeekFromRightJamb ? FMath::SmoothStep(.80f,.96f,T) : BearDoorClosure(T);
	const float Open = (bPeekFromRightJamb ? FMath::SmoothStep(.06f,.30f,T) : FMath::SmoothStep(.16f,.40f,T)) * (1.f - Shut);
	const float Out = bPeekFromRightJamb ? FMath::SmoothStep(.31f,.48f,T) : FMath::SmoothStep(.28f,.49f,T);
	// クマは勢いよく閉めても、カメラはゆっくり引く。
	const float Retreat = bPeekFromRightJamb ? FMath::SmoothStep(.65f,.78f,T) : FMath::SmoothStep(.62f, .96f, T);
	const float Close = Out * (1.f - Retreat);
	const float Pull = FMath::SmoothStep(HandoffStart, ApproachEnd, Seconds);
	const FVector Hinge = DoorBase;
	const float SwingSign = FVector::CrossProduct(Along, -Toward).Z;
	const FQuat Swing(FVector::UpVector, FMath::DegreesToRadians(47.f * Open * SwingSign));
	if (!bHatch) Leaf->SetWorldTransform(FTransform(Swing * Closed.GetRotation(), Closed.GetLocation(), Closed.GetScale3D()));
	if (bPeekFromRightJamb)
	{
		// 室内に突き出すレンガ壁の奥を通り、床の空いた場所で向きを変える。
		const float HopOut = 4.f * Out * (1.f - Out);
		const float HopBack = 4.f * Retreat * (1.f - Retreat);
		const FVector Feet = Hinge - Toward * (Width * 1.10f) + Along * (Width * FMath::Lerp(1.27f, .85f, Close))
		    + FVector::UpVector * (7.f * HopOut + 5.f * HopBack);
		const float LookAtPlayer = FMath::SmoothStep(.46f, .55f, T) * (1.f - FMath::SmoothStep(.61f, .70f, T));
		FRotator Face = (Toward - FMath::Lerp(1.30f, .40f, LookAtPlayer) * Along).Rotation();
		Face.Roll = 13.f * HopOut - 11.f * HopBack;
		FeaturedToy->SetWorldLocationAndRotation(Feet, Face);
		// アヒルはドア枠の陰に入ってから非表示にする。
		FeaturedToy->SetVisibility(Shut < 1.f);
	}
	else if (!bHatch)
	{
		PoseBear(T, Out, Shut, Swing);
		Fill->SetIntensity(18.f * (1.f-Pull));
	}
	// アヒルが跳ぶ前にカメラを落ち着かせ、目がぶれないようにする。
	const float Push = bResidential ? FMath::SmoothStep(.10f, .38f, T) * (1.f - FMath::SmoothStep(.79f, .98f, T)) : bPeekFromRightJamb
	    ? FMath::SmoothStep(.06f, .31f, T) * (1.f - FMath::SmoothStep(.78f, .98f, T)) : Close;
	FVector Start = Hinge + Toward * (Width * FMath::Lerp(1.72f, bPeekFromRightJamb ? .77f : 1.18f, Push))
	    + Along * (Width * FMath::Lerp(.54f, .79f, Push)) + FVector::UpVector * FMath::Lerp(112.f, bPeekFromRightJamb ? 43.f : 96.f, Push);
	const FVector WideAim = Hinge - Toward * 11.f + Along * (Width * .55f) + FVector::UpVector * 79.f;
	const FVector PeekAim = bPeekFromRightJamb
	    ? Hinge - Toward * (Width * 1.10f) + Along * (Width * .83f) + FVector::UpVector * 11.f
	    : Hinge - Toward * 11.f + Along * (Width * .84f) + FVector::UpVector * 42.f;
	FVector Aim = FMath::Lerp(WideAim, PeekAim, Push);
	if (bHatch) PoseHatch(T, Open, Out, Shut, Push, Start, Aim);
	else if (bResidential && Push > 0.f)
		Aim = FMath::Lerp(Aim, FeaturedToy->GetSocketLocation(TEXT("head")), .65f * Push);
	if (!bPeekFromRightJamb && FeaturedToy->IsVisible()) StepBearFeet(Seconds);
	// プレイヤーの視点に戻す前にステージの露出へ合わせる。
	GetCameraComponent()->PostProcessBlendWeight = 1.f - Pull;
	Eye = FMath::Lerp(Start, Eye, Pull);
	Look = FQuat::Slerp((Aim-Start).Rotation().Quaternion(), Look.Quaternion(), Pull).Rotator();
	const float CloseFOV = bHatch ? 45.f : bPeekFromRightJamb ? 28.f : (bResidential ? 36.f : 52.f);
	FOV = FMath::Lerp(FMath::Lerp(67.f, CloseFOV, Push), CameraFOV, Pull);
	const bool bDoorJustClosed = bAwaitingDoorImpact && Shut >= 1.f;
	bAwaitingDoorImpact = Shut < 1.f;
	return bDoorJustClosed;
}
