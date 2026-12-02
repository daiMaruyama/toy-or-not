#include "GamePlay/Items/TBGardenDrive.h"
#include "Components/PointLightComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	FVector RoadPoint(double T)
	{
		return FVector(-470. + 800. * T, -135. + 235. * T * T, 0.);
	}
}

ATBGardenDrive::ATBGardenDrive()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	auto* Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("GardenBounds"));
	Bounds->InitBoxExtent(FVector(950, 750, 750));
	Bounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Bounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	Bounds->SetGenerateOverlapEvents(false);
	SetRootComponent(Bounds);
	// Interior maps use different exposure volumes. Keep the exterior cut and playable cameras in the same light.
	auto* Exposure = CreateDefaultSubobject<UPostProcessComponent>(TEXT("OutdoorExposure"));
	Exposure->SetupAttachment(Bounds);
	Exposure->bUnbound = false;
	Exposure->Priority = 1000.f;
	Exposure->Settings.bOverride_AutoExposureMethod = true;
	Exposure->Settings.AutoExposureMethod = AEM_Manual;
	Exposure->Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Exposure->Settings.AutoExposureApplyPhysicalCameraExposure = false;
	Exposure->Settings.bOverride_AutoExposureBias = true;
	Exposure->Settings.AutoExposureBias = .5f;
	Exposure->Settings.bOverride_MotionBlurAmount = true;
	Exposure->Settings.MotionBlurAmount = 0.f;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Block(TEXT("/Engine/BasicShapes/Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Color(TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> GardenFlower(TEXT("/Game/Plants/SM_Amaryllis_01"));
	Flower = GardenFlower.Object;
	Cube = Block.Object;
	Sphere = Ball.Object;
	Paint = Color.Object;
	auto* Sun = CreateDefaultSubobject<UPointLightComponent>(TEXT("GardenDaylight"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetRelativeLocation(FVector(120, 50, 620));
	Sun->SetIntensityUnits(ELightUnits::Candelas);
	Sun->SetIntensity(85.f);
	Sun->SetAttenuationRadius(2200.f);
	Sun->SetLightColor(FLinearColor(1.f, .91f, .75f));
	Sun->SetCastShadows(true);
}

FTransform ATBGardenDrive::RoadPose(float Elapsed) const
{
	const float T = FMath::SmoothStep(GateCut, ParkTime, Elapsed);
	const FVector Forward(800., 470. * T, 0.);
	return FTransform(Forward.Rotation(), RoadPoint(T)) * GetActorTransform();
}

FTransform ATBGardenDrive::CameraPose(float Elapsed) const
{
	const FTransform Pose = RoadPose(Elapsed);
	const float Bend = FMath::SmoothStep(GateCut, ParkTime, Elapsed);
	const float Arrival = FMath::SmoothStep(ParkTime - .9f, ParkTime + .15f, Elapsed);
	const FVector Offset = FMath::Lerp(FVector(130, 140, 68), FVector(-56, 170, 57), Bend)
	    + Arrival * FVector(-62, 64, 47);
	const FVector Camera = Pose.GetLocation() + GetActorRotation().RotateVector(Offset);
	// The full-size House car unloads towards the camera. Frame its passenger side as it stops.
	const FVector Aim = Pose.TransformPosition(FVector(0, 32 * Arrival, 21));
	return FTransform((Aim - Camera).Rotation(), Camera);
}

FTransform ATBGardenDrive::GuestSpot(int32 Index) const
{
	const FVector Local(-280. + 82. * (Index / 6), -215. + 80. * (Index % 6), 1.);
	return FTransform(GetActorQuat(), GetActorTransform().TransformPosition(Local));
}

void ATBGardenDrive::BeginPlay()
{
	Super::BeginPlay();
	const auto MakePaint = [this](FLinearColor Color)
	{
		auto* Material = UMaterialInstanceDynamic::Create(Paint, this);
		if (Material) Material->SetVectorParameterValue(TEXT("Color"), Color);
		return Material;
	};
	auto* Grass = MakePaint(FLinearColor(.27f, .53f, .22f));
	auto* Leaf = MakePaint(FLinearColor(.12f, .36f, .20f));
	auto* Wood = MakePaint(FLinearColor(.69f, .45f, .24f));
	auto* Path = MakePaint(FLinearColor(.80f, .63f, .43f));
	auto* White = MakePaint(FLinearColor(.90f, .81f, .62f));
	auto* Sky = MakePaint(FLinearColor(.36f, .69f, .84f));
	auto* Roof = MakePaint(FLinearColor(.56f, .19f, .12f));
	const auto Part = [this](UStaticMesh* Mesh, UMaterialInterface* Material, FVector Center, FVector Size,
	                         bool bSolid = false, FRotator Rotation = FRotator::ZeroRotator)
	{
		auto* Piece = NewObject<UStaticMeshComponent>(this);
		Piece->SetupAttachment(RootComponent);
		Piece->SetStaticMesh(Mesh);
		Piece->SetMaterial(0, Material);
		Piece->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
		Piece->SetGenerateOverlapEvents(false);
		Piece->SetCanEverAffectNavigation(false);
		Piece->SetRelativeTransform(FTransform(Rotation, Center, Size / 100.));
		Piece->RegisterComponent();
	};
	Part(Cube, Grass, FVector(0, 0, -10), FVector(1600, 1100, 20), true);
	for (int32 I = -1; I < 15; ++I)
	{
		const FVector A = RoadPoint(I / 12.), B = RoadPoint((I + 1) / 12.);
		Part(Cube, Path, (A + B) * .5, FVector((B - A).Size() + 3., 149., 1.), false, (B - A).Rotation());
	}
	for (int32 I = 0; I < 9; ++I)
	{
		const FVector Edge = RoadPoint(.56 + I * .08) + FVector(0, -82, 3);
		Part(Cube, White, Edge, FVector(66, 10, 7), false, FRotator(0, 22 + 2 * I, 0));
	}
	if (Flower)
	{
		const FBox Bounds = Flower->GetBoundingBox();
		for (int32 I = 0; I < 10; ++I)
		{
			const double Scale = (48. + (I % 3) * 9.) / FMath::Max(1., Bounds.GetSize().Z);
			const FVector Base = RoadPoint(.49 + I * .073) + FVector(-20., -128. - 21. * (I % 2), 0.);
			auto* Plant = NewObject<UStaticMeshComponent>(this);
			Plant->SetupAttachment(RootComponent);
			Plant->SetStaticMesh(Flower);
			Plant->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Plant->SetCanEverAffectNavigation(false);
			Plant->SetRelativeTransform(FTransform(FRotator(0, 53. * I, 0), Base - FVector(0, 0, Bounds.Min.Z * Scale), FVector(Scale)));
			Plant->RegisterComponent();
		}
	}
	// Painted garden walls enclose the full movement area, including human jumps.
	for (const float Side : {-1.f, 1.f})
	{
		Part(Cube, Sky, FVector(0, 550 * Side, 340), FVector(1620, 16, 700), true);
		Part(Cube, Sky, FVector(800 * Side, 0, 340), FVector(16, 1100, 700), true);
		Part(Cube, White, FVector(0, 498 * Side, 49), FVector(1580, 8, 12));
		for (int32 I = -9; I <= 9; ++I)
			Part(Cube, White, FVector(I * 80, 500 * Side, 42), FVector(24, 12, 84));
		for (int32 I = -2; I <= 2; ++I)
			Part(Sphere, Leaf, FVector(I * 270 + 37, Side * 423, 42), FVector(190, 110, 100));
	}
	Part(Cube, White, FVector(-650, -130, 120), FVector(175, 360, 240), true);
	Part(Cube, Roof, FVector(-650, -130, 249), FVector(211, 394, 20));
	Part(Cube, Wood, FVector(-558, -135, 75), FVector(10, 110, 150));
	for (const float Y : {-235.f, -35.f})
		Part(Cube, Sky, FVector(-558, Y, 132), FVector(9, 61, 65));
	for (const FVector Trunk : {FVector(530, -260, 77), FVector(-380, 310, 77)})
	{
		Part(Cube, Wood, Trunk, FVector(38, 38, 154), true);
		Part(Sphere, Leaf, Trunk + FVector(0, 0, 126), FVector(200, 175, 207));
	}
}
