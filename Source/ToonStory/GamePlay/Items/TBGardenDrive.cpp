#include "GamePlay/Items/TBGardenDrive.h"
#include "Components/PointLightComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PostProcessComponent.h"
#include "Engine/LevelStreamingDynamic.h"

namespace
{
	FVector RoadPoint(double T)
	{
		return FVector(-470. + 800. * T, 5. + 95. * T * T, 0.);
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
	// Like the toy box, keep the walkable enclosure authoritative even while scenery is streaming.
	auto AddBoundary = [this](FName Name, FVector Center, FVector Extent)
	{
		auto* Wall = CreateDefaultSubobject<UBoxComponent>(Name);
		Wall->SetupAttachment(RootComponent);
		Wall->InitBoxExtent(Extent);
		Wall->SetRelativeLocation(Center);
		Wall->SetCollisionProfileName(TEXT("BlockAll"));
		Wall->SetGenerateOverlapEvents(false);
	};
	AddBoundary(TEXT("DeckFloor"), {0,0,-12}, {724,413,12});
	AddBoundary(TEXT("WestEdge"), {-718,0,340}, {6,413,345});
	AddBoundary(TEXT("EastEdge"), {718,0,340}, {6,413,345});
	AddBoundary(TEXT("BackEdge"), {0,-387,340}, {724,6,345});
	AddBoundary(TEXT("FrontEdge"), {0,405,340}, {724,6,345});
	auto CelebrationEdge = [this](FName Name, FVector Location, FVector Extent)
	{
		auto* Edge = CreateDefaultSubobject<UBoxComponent>(Name);
		Edge->SetupAttachment(RootComponent);
		Edge->SetRelativeLocation(Location);
		Edge->InitBoxExtent(Extent);
		Edge->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Edge->SetCollisionResponseToAllChannels(ECR_Ignore);
		Edge->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		Edge->SetGenerateOverlapEvents(false);
	};
	CelebrationEdge(TEXT("PlantBedLeft"), {163,85,260}, {4,127,267});
	CelebrationEdge(TEXT("PlantBedRight"), {466,85,260}, {4,127,267});
	CelebrationEdge(TEXT("PlantBedBack"), {315,-39,260}, {155,4,267});
	CelebrationEdge(TEXT("DeckLip"), {315,208,260}, {155,4,267});
	auto* Sun = CreateDefaultSubobject<UPointLightComponent>(TEXT("GardenDaylight"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetRelativeLocation(FVector(120, 50, 620));
	Sun->SetIntensityUnits(ELightUnits::Candelas);
	Sun->SetIntensity(145.f);
	Sun->SetAttenuationRadius(2200.f);
	Sun->SetLightColor(FLinearColor(1.f, .91f, .75f));
	Sun->SetCastShadows(true);
}

FTransform ATBGardenDrive::RoadPose(float Elapsed) const
{
	const float T = FMath::SmoothStep(GateCut, ParkTime, Elapsed);
	const FVector Forward(800., 190. * T, 0.);
	return FTransform(Forward.Rotation(), RoadPoint(T)) * GetActorTransform();
}

float ATBGardenDrive::GateFlash(float Seconds)
{
	return FMath::SmoothStep(GateCut - .34f, GateCut, Seconds) * (1.f - FMath::SmoothStep(GateCut, GateCut + .25f, Seconds));
}

float ATBGardenDrive::CameraFieldOfView(float Seconds)
{
	return FMath::Lerp(90.f, 54.f, FMath::SmoothStep(ParkTime - 1.f, FreeTime, Seconds));
}

FTransform ATBGardenDrive::CameraPose(float Elapsed) const
{
	const FTransform Pose = RoadPose(Elapsed);
	// Pace the front wheel along the curb, then let the car pull ahead into the wide shot.
	const float Dolly = FMath::SmoothStep(GateCut, ParkTime - .55f, Elapsed);
	const FVector TrackingOffset = FMath::Lerp(FVector(62, 52, 10), FVector(-38, 69, 16), Dolly);
	const FVector TrackingEye = Pose.TransformPosition(TrackingOffset);
	const FVector TrackingAim = Pose.TransformPosition(FVector(3, -2, 8));
	const FVector WideEye = GetActorTransform().TransformPosition(FVector(316, 359, 83));
	const FVector Crossing = GetActorTransform().TransformPosition(FVector(315, 70, 13));
	const float Stop = FMath::SmoothStep(ParkTime - .85f, ParkTime, Elapsed);
	const float Landing = FMath::SmoothStep(ParkTime, FreeTime, Elapsed);
	const FVector CloseEye = GetActorTransform().TransformPosition(FVector(317, 235, 42));
	const FVector Toys = GetActorTransform().TransformPosition(FVector(321, 113, 12));
	const FVector Eye = FMath::Lerp(FMath::Lerp(TrackingEye, WideEye, Stop), CloseEye, Landing);
	const FVector Aim = FMath::Lerp(FMath::Lerp(TrackingAim, Crossing, Stop), Toys, Landing);
	return FTransform((Aim - Eye).Rotation(), Eye);
}

FTransform ATBGardenDrive::GuestSpot(int32 Index) const
{
	const FVector Local(210. + 62. * (Index % 4), 6. + 58. * (Index / 4), 1.);
	return FTransform(GetActorQuat(), GetActorTransform().TransformPosition(Local));
}

void ATBGardenDrive::BeginPlay()
{
	Super::BeginPlay();
	bool bSuccess = false;
	// The same package name on server and clients is required for network level visibility.
	Stage = ULevelStreamingDynamic::LoadLevelInstance(this, TEXT("/Game/Maps/GardenExit/TB_FrontWalkExit"),
	    GetActorLocation(), GetActorRotation(), bSuccess, TEXT("TB_GardenExit_Instance"));
	if (!bSuccess) UE_LOG(LogTemp, Warning, TEXT("Could not load the garden exit stage"));
}

bool ATBGardenDrive::HasStage() const
{
	return IsValid(Stage);
}

bool ATBGardenDrive::IsStageVisible() const
{
	return HasStage() && Stage->IsLevelVisible();
}

void ATBGardenDrive::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Stage) Stage->SetIsRequestingUnloadAndRemoval(true);
	Super::EndPlay(Reason);
}
