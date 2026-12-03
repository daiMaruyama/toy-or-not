#include "GamePlay/TBEntranceCamera.h"
#include "GamePlay/TBHumanEntrance.h"
#include "Data/TBCinematicShots.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"

ATBEntranceCamera::ATBEntranceCamera()
{
	bReplicates = false;
	Bear = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("PeekingBear"));
	Leaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MovingDoor"));
	for (UPrimitiveComponent* Part : {static_cast<UPrimitiveComponent*>(Bear), static_cast<UPrimitiveComponent*>(Leaf)})
	{
		Part->SetupAttachment(GetRootComponent());
		Part->SetAbsolute(true, true, true);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetOnlyOwnerSee(true);
		Part->SetLightingChannels(true,true,false);
		Part->SetCastShadow(false);
		Part->bAffectDynamicIndirectLighting = false;
		Part->bAffectDistanceFieldLighting = false;
		Part->bVisibleInRayTracing = false;
	}
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Mesh(TEXT("/Game/Characters/ToyCollectionRealistic/TeddyBear/SK_TeddyBear"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Escape(TEXT("/Game/Characters/ToyCollectionRealistic/TeddyBear/AN_Run"));
	Bear->SetSkeletalMeshAsset(Mesh.Object);
	Run = Escape.Object;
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
	const FBox Bounds = Door->GetStaticMesh()->GetBoundingBox().TransformBy(FTransform(Closed.GetScale3D()));
	const bool AlongY = Bounds.GetSize().Y >= Bounds.GetSize().X;
	Width = FMath::Max(20., AlongY ? Bounds.GetSize().Y : Bounds.GetSize().X);
	Along = Closed.TransformVectorNoScale(AlongY ? FVector(0,FMath::Sign(Bounds.GetCenter().Y),0) :
	    FVector(FMath::Sign(Bounds.GetCenter().X),0,0)).GetSafeNormal2D();
	Toward = FVector::CrossProduct(FVector::UpVector, Along);
	if (FVector::DotProduct(Toward, Entrance.ApproachStart->GetComponentLocation() - Closed.GetLocation()) < 0) Toward *= -1;
	Fill->SetWorldLocation(Closed.GetLocation() + Along * Width * .82 + Toward * 20. + FVector(0,0,69));
	Bear->SetWorldScale3D(FVector(3.35));
	Bear->PlayAnimation(Run, true);
	Bear->SetPlayRate(0);
}

void ATBEntranceCamera::HideOriginalDoor(TSet<FPrimitiveComponentId>& Hidden) const
{
	for (const auto& Part : Original)
		if (Part.IsValid()) Hidden.Add(Part->GetPrimitiveSceneId());
}

void ATBEntranceCamera::Pose(float Seconds, FVector& Eye, FRotator& Look, float& FOV)
{
	using namespace TB::EntranceShot;
	const float T = FMath::Clamp(Seconds / PeekEnd, 0.f, 1.f);
	const float Open = FMath::SmoothStep(.16f,.40f,T) * (1.f-FMath::SmoothStep(.76f,.88f,T));
	const float Out = FMath::SmoothStep(.28f,.49f,T);
	const float RunAway = FMath::SmoothStep(.67f,.89f,T);
	const FVector Hinge = Closed.GetLocation();
	const float SwingSign = FVector::CrossProduct(Along, -Toward).Z;
	Leaf->SetWorldLocationAndRotation(Hinge, FQuat(FVector::UpVector, FMath::DegreesToRadians(47.f * Open * SwingSign)) * Closed.GetRotation());
	Leaf->SetWorldScale3D(Closed.GetScale3D());
	const FVector Feet = Hinge + Along * (Width * .79f + (1.f-Out)*24.f - RunAway*35.f)
	    - Toward * (Width*.61f + RunAway*80.f);
	FRotator Face = FMath::Lerp(Toward.Rotation(), (-Along-Toward).Rotation(), RunAway);
	Face.Roll = -26.f * Out * (1.f-RunAway);
	Bear->SetWorldLocationAndRotation(Feet, Face);
	if (Run && T < .91f) Bear->SetPosition(FMath::Fmod(FMath::Max(0.f,T-.65f)*PeekEnd*1.7f, FMath::Max(.01f,Run->GetPlayLength())), false);
	Bear->SetVisibility(T < .91f);
	const FVector Start = Hinge + Toward * (Width*1.12f) + Along * (Width*.79f) + FVector(0,0,96);
	const FVector Aim = Hinge - Toward * 11.f + Along * (Width*.84f) + FVector(0,0,42);
	const float Pull = FMath::SmoothStep(HandoffStart, ApproachEnd, Seconds);
	Fill->SetIntensity(18.f * (1.f-Pull));
	Eye = FMath::Lerp(Start, Eye, Pull);
	Look = FQuat::Slerp((Aim-Start).Rotation().Quaternion(), Look.Quaternion(), Pull).Rotator();
	FOV = FMath::Lerp(47.f, CameraFOV, Pull);
}
