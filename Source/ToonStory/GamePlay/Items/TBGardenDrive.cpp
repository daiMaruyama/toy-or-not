#include "GamePlay/Items/TBGardenDrive.h"
#include "Components/PointLightComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PostProcessComponent.h"
#include "ContentStreaming.h"
#include "Engine/LevelStreamingDynamic.h"

namespace
{
	// The car starts just clear of the porch steps and parks on the walk beside the lawn.
	const FVector Parking(55, 0, 0);
	constexpr double Travel = 210.;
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
	Exposure->Settings.AutoExposureBias = -.25f;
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
		Edge->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
		Edge->SetGenerateOverlapEvents(false);
	};
	CelebrationEdge(TEXT("PlantBedLeft"), Parking + FVector(-125,0,260), {4,83,267});
	CelebrationEdge(TEXT("PlantBedRight"), Parking + FVector(93,0,260), {4,83,267});
	CelebrationEdge(TEXT("PlantBedBack"), Parking + FVector(-16,-81,260), {113,4,267});
	CelebrationEdge(TEXT("DeckLip"), Parking + FVector(-16,81,260), {113,4,267});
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
	// Enter the shot at speed and ease to a stop beside the lawn.
	const double A = FMath::Clamp(Elapsed / ParkTime, 0.f, 1.f);
	const double Remaining = (1. - A) * (1. - A * A);
	const FVector Point = Parking + FVector(Travel * Remaining, 12. * Remaining * Remaining, 0.);
	const FVector Forward(-Travel, -24. * Remaining, 0.);
	return FTransform(Forward.Rotation(), Point) * GetActorTransform();
}

float ATBGardenDrive::CameraFieldOfView(float Seconds)
{
	return FMath::Lerp(52.f, 55.f, FMath::SmoothStep(ParkTime - 1.f, FreeTime, Seconds));
}

FTransform ATBGardenDrive::CameraPose(float Elapsed) const
{
	const FTransform Pose = RoadPose(Elapsed);
	// Look across the car toward the neighbor's driveway and fence, staying on the same side through dismount.
	const FVector TrackingEye = Pose.TransformPosition(FVector(104, 90, 42));
	const FVector TrackingAim = Pose.TransformPosition(FVector(-6, -3, 6));
	const FVector LandingEye = GetActorTransform().TransformPosition(Parking + FVector(-128, -118, 48));
	const FVector Toys = GetActorTransform().TransformPosition(Parking + FVector(-12, 12, 9));
	const float Landing = FMath::SmoothStep(ParkTime - 1.f, FreeTime, Elapsed);
	const FVector Eye = FMath::Lerp(TrackingEye, LandingEye, Landing);
	const FVector Aim = FMath::Lerp(TrackingAim, Toys, Landing);
	return FTransform((Aim - Eye).Rotation(), Eye);
}

FTransform ATBGardenDrive::GuestSpot(int32 Index) const
{
	constexpr double Columns[] = {0., -44., 44., 88.};
	const FVector Local = Parking + FVector(-18. + Columns[Index % UE_ARRAY_COUNT(Columns)], 42. - 44. * (Index / 4), 1.);
	return FTransform(GetActorQuat(), GetActorTransform().TransformPosition(Local));
}

void ATBGardenDrive::BeginPlay()
{
	Super::BeginPlay();
	bool bSuccess = false;
	// The same package name on server and clients is required for network level visibility.
	const FString InstanceName(TEXT("TB_GardenExit_Instance"));
	ULevelStreamingDynamic::FLoadLevelInstanceParams Params(GetWorld(), TEXT("/Game/Maps/GardenExit/TB_MapleFrontWalk"), GetActorTransform());
	Params.OptionalLevelNameOverride = &InstanceName;
	Params.bAllowReuseExitingLevelStreaming = true;
	Stage = ULevelStreamingDynamic::LoadLevelInstance(Params, bSuccess);
	if (!bSuccess)
	{
		UE_LOG(LogTemp, Warning, TEXT("Could not load the garden exit stage"));
	}
	else if (GetNetMode() != NM_DedicatedServer)
	{
		// Give the opening shot texture-streaming priority while the players are still at the ignition.
		IStreamingManager::Get().AddViewLocation(CameraPose(0.f).GetLocation(), 1.f, false, FreeTime);
	}
}

bool ATBGardenDrive::HasStage() const
{
	return IsValid(Stage) && Stage->GetLevelStreamingState() != ELevelStreamingState::FailedToLoad;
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
