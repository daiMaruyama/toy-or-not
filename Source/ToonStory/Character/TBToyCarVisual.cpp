// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBToyCarVisual.h"
#include "TBCharacter.h"
#include "TBToyPresentation.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// SM_MinicarBody のローカル座標。前方は +Y、左右の車軸は X 方向。
	constexpr double TireRadius = 1.965;
	constexpr double HalfTrack = 4.30652;
	constexpr double FrontAxle = 7.52837;
	constexpr double RearAxle = -6.36305;
}

ATBToyCarVisual::ATBToyCarVisual()
{
	PrimaryActorTick.bCanEverTick = false;
	auto* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Car = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Car"));
	Car->SetupAttachment(Root);
	Car->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Car->SetGenerateOverlapEvents(false);
	Car->SetCanEverAffectNavigation(false);
	Car->SetRelativeRotation(FRotator(0, -90, 0));
	Car->SetRelativeScale3D(FVector(.85f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/Characters/Toys/SM_MinicarBody"));
	Car->SetStaticMesh(Mesh.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Tire(TEXT("/Game/Characters/Toys/SM_MinicarWheel"));
	const FName Names[] = {TEXT("FrontLeft"), TEXT("FrontRight"), TEXT("RearLeft"), TEXT("RearRight")};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Wheels); ++Index)
	{
		auto* Wheel = CreateDefaultSubobject<UStaticMeshComponent>(Names[Index]);
		Wheels[Index] = Wheel;
		Wheel->SetupAttachment(Car);
		Wheel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Wheel->SetGenerateOverlapEvents(false);
		Wheel->SetCanEverAffectNavigation(false);
		Wheel->SetStaticMesh(Tire.Object);
		const bool Right = Index % 2 != 0;
		Wheel->SetRelativeLocation(FVector(Right ? -HalfTrack : HalfTrack, Index < 2 ? FrontAxle : RearAxle, TireRadius));
		Wheel->SetRelativeRotation(FRotator(0, Right ? 180. : 0., 0));
	}
}

void ATBToyCarVisual::Animate(float Speed, bool Frozen)
{
	auto* Pawn = Cast<ATBCharacter>(GetOwner());
	TBToyPresentation::ApplyCarEmote(Car, Pawn);
	if (Frozen || (Pawn && Pawn->Carrier))
	{
		Heading.Reset();
		if (Pawn && Pawn->Carrier)
		{
			SetActorRelativeRotation(FRotator::ZeroRotator);
		}
		UpdateWheels(0, 0, 0, 0);
		return;
	}
	const float DeltaSeconds = GetWorld()->GetDeltaSeconds();
	double Turn = 0.;
	double RollingSpeed = Speed;
	if (Pawn && Speed > 1.f)
	{
		// 親の視点が先に回っても、車体は直前の走行方向から最短の弧で追いつく。
		const double Previous = Heading.Get(GetActorRotation().Yaw);
		Turn = FMath::FindDeltaAngleDegrees(Previous, Pawn->GetVelocity().Rotation().Yaw);
		const double Limit = 480. * DeltaSeconds;
		const double Step = FMath::Clamp(Turn * (1. - FMath::Exp(-21. * DeltaSeconds)), -Limit, Limit);
		Heading = FRotator::NormalizeAxis(Previous + Step);
		SetActorRotation(FRotator(0, Heading.GetValue(), 0));
		// 切り返しでは車体が追いつくまで後退する。横滑りは転がりに含めない。
		if (!Pawn->GetVelocity().IsNearlyZero())
		{
			RollingSpeed *= FMath::Cos(FMath::DegreesToRadians(Turn - Step));
		}
	}
	else
	{
		Heading.Reset();
	}
	UpdateWheels(Speed, RollingSpeed, Turn, DeltaSeconds);
}

void ATBToyCarVisual::UpdateWheels(float Speed, double RollingSpeed, double Turn, float DeltaSeconds)
{
	const double Radius = TireRadius * Car->GetComponentScale().Z;
	if (Speed <= 1.f || Radius <= UE_SMALL_NUMBER)
	{
		if (Steering == 0.) return;
		Steering = 0.;
	}
	else
	{
		Spin = FRotator::NormalizeAxis(Spin + FMath::RadiansToDegrees(RollingSpeed * DeltaSeconds / Radius));
		const double Target = FMath::Clamp(Turn * .36, -10., 10.);
		Steering = FMath::Lerp(Steering, Target, 1. - FMath::Exp(-24. * DeltaSeconds));
	}
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Wheels); ++Index)
	{
		const bool Right = Index % 2 != 0;
		const double Yaw = (Right ? 180. : 0.) + (Index < 2 ? Steering : 0.);
		Wheels[Index]->SetRelativeRotation(FRotator(0, Yaw, Right ? -Spin : Spin));
	}
}

void ATBToyCarVisual::Ground(UChildActorComponent* Visual, float FloorZ)
{
	const FBox Bounds = Car->CalcBounds(Car->GetComponentTransform()).GetBox();
	Visual->AddWorldOffset(FVector(0, 0, FloorZ - Bounds.Min.Z));
}

void ATBToyCarVisual::Grip(UChildActorComponent* Visual, const FVector& Position)
{
	SetActorRelativeRotation(FRotator::ZeroRotator);
	const FVector Center = Car->CalcBounds(Car->GetComponentTransform()).Origin;
	Visual->AddWorldOffset(Position - Center);
}

bool ATBToyCarVisual::CarryContacts(const ATBCharacter* Human, FVector& Left, FVector& Right) const
{
	if (!Human || !Car->GetStaticMesh())
	{
		return false;
	}
	// Support the underside from both sides, leaving room for the palms outside the narrow body.
	const FBox Bounds = Car->GetStaticMesh()->GetBoundingBox();
	const float HalfWidth = Bounds.GetExtent().X * Car->GetComponentScale().X;
	const float HalfHeight = Bounds.GetExtent().Z * Car->GetComponentScale().Z;
	const FVector Center = Human->GetCarryGripLocation() - FVector(0, 0, HalfHeight * .45f);
	Left = Center - Human->GetActorRightVector() * (HalfWidth + 3.f);
	Right = Center + Human->GetActorRightVector() * (HalfWidth + 3.f);
	return true;
}
