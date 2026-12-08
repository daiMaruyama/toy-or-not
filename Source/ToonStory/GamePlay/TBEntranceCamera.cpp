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

// SK_TeddyBear's rigid plush arms are sewn inboard of their imported bone origins.
// Rotate about each arm's innermost rest vertex, in mesh space, as the torso moves.
FTransform BearArmPose(const FTransform& Rest, const FQuat& Swing)
{
	const FVector Shoulder(.0749, Rest.GetLocation().Y > 0. ? .5328 : -.4218, 6.3497);
	return FTransform(Swing * Rest.GetRotation(),
	    Shoulder + Swing.RotateVector(Rest.GetLocation() - Shoulder), Rest.GetScale3D());
}

// The palm first takes the weight of the leaf, then sends it into the frame.
// Keep velocity at impact; easing to a stop makes the heavy door look motorised.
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
	// This light reaches only the performance meshes, leaving the hiding players' room untouched.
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
	// Some authored levels keep a decorative door at the very same hinge as the gameplay door.
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		auto* Part = It->GetStaticMeshComponent();
		if (!Part->GetStaticMesh() || !Part->GetComponentLocation().Equals(Closed.GetLocation(), 3.f)) continue;
		const FString Name = Part->GetStaticMesh()->GetName();
		if (Name.Contains(TEXT("Door")) && !Name.Contains(TEXT("Frame"))) Original.Add(Part);
	}
	// Demo+ scales its 93 cm door mesh to a 120 cm opening. Measure the installed leaf for the duck's marks.
	const FVector MarkScale = bPeekFromRightJamb || bResidential ? Closed.GetScale3D() : FVector::OneVector;
	const FBox Bounds = Door->GetStaticMesh()->GetBoundingBox().TransformBy(FTransform(FQuat::Identity, FVector::ZeroVector, MarkScale));
	// The loft lid is wider along its hinge than across its swing.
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
	// Use the paw nearest the hinge so the bear's face stays on the gap side.
	if (bResidential && FVector::DotProduct(Toward.Rotation().RotateVector(FVector::RightVector), Along) > 0.)
		PawSide = -1.f;
	PawBone = PawSide > 0.f ? TEXT("arm_L") : TEXT("arm_R");
	FreeArmBone = PawSide > 0.f ? TEXT("arm_R") : TEXT("arm_L");
	RestArm = Bear.GetBoneTransformByName(PawBone, EBoneSpaces::ComponentSpace);
	RestFreeArm = Bear.GetBoneTransformByName(FreeArmBone, EBoneSpaces::ComponentSpace);
	RestHead = Bear.GetBoneTransformByName(BearHead, EBoneSpaces::ComponentSpace);
	if (bResidential)
	{
		// Sample the surface the bear walks on once, on the far side of the doorway.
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
		// The front sole can land on the raised timber edging around the stair opening.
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

// The rig has one bone per arm. Shorten the planted reach as the bear
// leans in, then extend it again; placement uses the actual posed paw offset.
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
	const float Step = (bResidential ? .45f : 1.f) *
	    (16.f * FMath::Sin(PI * FMath::SmoothStep(.36f, .58f, T)) - 13.f * Brace + 21.f * FollowThrough);
	for (int32 Leg = 0; Leg < UE_ARRAY_COUNT(BearThighs); ++Leg)
		RotateBone(BearThighs[Leg], RestThighs[Leg], FRotator(Leg == 0 ? Step : -Step, 0.f, 0.f));

	const FVector RestDirection = FVector(0., .55 * PawSide, -.84).GetSafeNormal();
	const FVector ExtendedDirection = FVector(.65, .75 * PawSide, .12).GetSafeNormal();
	const FQuat Lift = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(RestDirection, ExtendedDirection), Reach);
	const FTransform Arm = BearArmPose(RestArm, Lift);
	Bear.SetBoneTransformByName(PawBone, Arm, EBoneSpaces::ComponentSpace);
	return (Arm.GetLocation() + Lift.RotateVector(RestDirection) * 2.4) * Bear.GetComponentScale();
}

// Keep the body on the open side of the edge. The reaching paw approaches it
// horizontally, so a lowering hatch cannot drag the feet through the landing.
void ATBEntranceCamera::PlaceBearAtEdge(const FVector& Edge, const FVector& Inward, const FVector& Paw, float Engage, float HideDistance)
{
	const FRotator GripFace(0., Inward.Rotation().Yaw - Paw.Rotation().Yaw, 0.);
	const FQuat Face = FQuat::Slerp(Toward.Rotation().Quaternion(), GripFace.Quaternion(), Engage);
	// The single arm bone extends past the end of the plush pad. Seat the rendered
	// pad against the rim at full reach, leaving the head room while it turns.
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
	Bear.SetWorldLocationAndRotation(FMath::Lerp(FMath::Lerp(PeekMark, PushMark, Reach), BehindDoor, Release), Face);
}

void ATBEntranceCamera::PoseHatch(float T, float Open, float Peek, float Shut, float Push, FVector& Eye, FVector& Aim)
{
	// From the top step the bear can pull down the far end of the lid.
	// Viewing it along the stairs keeps the side stringer out of the sightline.
	const FQuat Rotation = FQuat::Slerp(Closed.GetRotation(), HatchOpen, .39f * Open);
	Leaf->SetWorldTransform(FTransform(Rotation, Closed.GetLocation(), Closed.GetScale3D()));
	Eye = Closed.GetLocation() + Along * (Width * FMath::Lerp(.51f, .81f, Push)) + Toward * FMath::Lerp(146.f, -82.f, Push)
	    + FVector::UpVector * FMath::Lerp(-83.f, 10.f, Push);
	Aim = Closed.GetLocation() + Along * (Width * .5f);
	FeaturedToy->SetVisibility(T < .96f);
	// Once the lens has left the closed lid, the handoff only needs this wide camera mark.
	if (T >= 1.f) return;
	const FQuat Swing = Rotation * Closed.GetRotation().Inverse();
	const FVector FarEdge = Closed.GetLocation() - Toward * HatchHalfLength;
	const float Reach = FMath::SmoothStep(.43f, .60f, T);
	const float Tuck = FMath::SmoothStep(.34f, .75f, Shut);
	const float Engage = Reach * (1.f - Tuck);
	const FVector Paw = PoseBearPush(T, Shut, Engage);
	const FVector Rail = Swing.RotateVector(Along);
	// Follow the rim at paw height; let go before it reaches the last stair.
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
	// Lens movement keeps its original, gentler pullback even as the bear slams the leaf.
	const float Retreat = bPeekFromRightJamb ? FMath::SmoothStep(.65f,.78f,T) : FMath::SmoothStep(.62f, .96f, T);
	const float Close = Out * (1.f - Retreat);
	const float Pull = FMath::SmoothStep(HandoffStart, ApproachEnd, Seconds);
	const FVector Hinge = DoorBase;
	const float SwingSign = FVector::CrossProduct(Along, -Toward).Z;
	const FQuat Swing(FVector::UpVector, FMath::DegreesToRadians(47.f * Open * SwingSign));
	if (!bHatch) Leaf->SetWorldTransform(FTransform(Swing * Closed.GetRotation(), Closed.GetLocation(), Closed.GetScale3D()));
	if (bPeekFromRightJamb)
	{
		// The brick return extends into the room. Cross on the clear floor behind its far end.
		const float HopOut = 4.f * Out * (1.f - Out);
		const float HopBack = 4.f * Retreat * (1.f - Retreat);
		const FVector Feet = Hinge - Toward * (Width * 1.10f) + Along * (Width * FMath::Lerp(1.27f, .85f, Close))
		    + FVector::UpVector * (7.f * HopOut + 5.f * HopBack);
		const float LookAtPlayer = FMath::SmoothStep(.46f, .55f, T) * (1.f - FMath::SmoothStep(.61f, .70f, T));
		FRotator Face = (Toward - FMath::Lerp(1.30f, .40f, LookAtPlayer) * Along).Rotation();
		Face.Roll = 13.f * HopOut - 11.f * HopBack;
		FeaturedToy->SetWorldLocationAndRotation(Feet, Face);
		// The jamb, not a visibility cut, conceals the duck on its way in and out.
		FeaturedToy->SetVisibility(Shut < 1.f);
	}
	else if (!bHatch)
	{
		PoseBear(T, Out, Shut, Swing);
		Fill->SetIntensity(18.f * (1.f-Pull));
	}
	// Settle the lens before the hop so the eyes do not smear across the frame.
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
	// Match the stage exposure before the camera hands over to the player.
	GetCameraComponent()->PostProcessBlendWeight = 1.f - Pull;
	Eye = FMath::Lerp(Start, Eye, Pull);
	Look = FQuat::Slerp((Aim-Start).Rotation().Quaternion(), Look.Quaternion(), Pull).Rotator();
	const float CloseFOV = bHatch ? 45.f : bPeekFromRightJamb ? 28.f : (bResidential ? 36.f : 52.f);
	FOV = FMath::Lerp(FMath::Lerp(67.f, CloseFOV, Push), CameraFOV, Pull);
	const bool bDoorJustClosed = bAwaitingDoorImpact && Shut >= 1.f;
	bAwaitingDoorImpact = Shut < 1.f;
	return bDoorJustClosed;
}
