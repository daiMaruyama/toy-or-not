#include "GamePlay/Items/TBGardenDrive.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Character/TBCharacter.h"
#include "GamePlay/Items/TBEscapeVehicle.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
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

bool FTBGardenView::Update(APlayerController& Player, const ATBGameState& State, TWeakObjectPtr<ACameraActor>& Camera, bool& Fading)
{
	const float Seconds = State.ResultElapsed();
	const bool Revealed = State.IsResultRevealed();
	const auto* Garden = State.ResultGarden.Get();
	const bool StageVisible = Garden && Garden->IsStageVisible();
	const bool bWaitingForWalk = RevealAt < 0.f && Seconds < ATBGardenDrive::ParkTime && (!Garden || (!StageVisible && Garden->HasStage()));
	if (!Camera.IsValid())
	{
		Camera = Player.GetWorld()->SpawnActor<ACameraActor>();
		// Hold the last indoor framing while the car and its attached pawn move to the walk.
		if (Camera.IsValid() && Player.PlayerCameraManager)
		{
			const auto& LastView = Player.PlayerCameraManager->GetCameraCacheView();
			Camera->SetActorLocationAndRotation(LastView.Location, LastView.Rotation);
			Camera->GetCameraComponent()->SetFieldOfView(LastView.FOV);
			Player.SetViewTarget(Camera.Get());
		}
	}
	const bool bInside = Seconds < ATBGardenDrive::GateCoverSeconds || bWaitingForWalk;
	if (!bInside && RevealAt < 0.f)
	{
		RevealAt = Seconds;
		if (Player.PlayerCameraManager) Player.PlayerCameraManager->SetGameCameraCutThisFrame();
	}
	const float Shade = bInside ? FMath::SmoothStep(0.f, ATBGardenDrive::GateCoverSeconds, Seconds)
	    : 1.f - FMath::SmoothStep(RevealAt, RevealAt + ATBGardenDrive::GateRevealSeconds, Seconds);
	if (Player.PlayerCameraManager && Shade > 0.f)
	{
		Player.PlayerCameraManager->SetManualCameraFade(Shade, FLinearColor::Black, false);
		Fading = true;
	}
	else if (Player.PlayerCameraManager && Fading)
	{
		Player.PlayerCameraManager->StopCameraFade();
		Fading = false;
	}
	if (bInside)
	{
		return false;
	}
	if (Camera.IsValid())
	{
		const bool Fixed = Revealed;
		if (!Fixed || !bFixed || Player.GetViewTarget() != Camera.Get())
		{
			Camera->SetActorTransform(Garden ? Garden->CameraPose(Seconds) : State.ResultShot);
			Camera->GetCameraComponent()->SetFieldOfView(ATBGardenDrive::CameraFieldOfView(Seconds));
		}
		bFixed = Fixed;
		if (Revealed) Player.SetControlRotation(FRotator(0, Camera->GetActorRotation().Yaw, 0));
		if (Player.GetViewTarget() != Camera.Get())
		{
			Player.SetViewTarget(Camera.Get());
			if (Player.PlayerCameraManager) Player.PlayerCameraManager->SetGameCameraCutThisFrame();
		}
	}
	return Revealed;
}

void ATBGardenDrive::DismountPassengers(const ATBGameState& State, ATBEscapeVehicle& Vehicle) const
{
	const int32 Total = State.EscapedPlayers.Num();
	// Spread the exits over the same short interval even with a full car or a late server tick.
	while (!Vehicle.Passengers.IsEmpty())
	{
		const int32 Done = Total - Vehicle.Passengers.Num();
		const float Due = ATBGardenDrive::ParkTime + ATBGardenDrive::DismountWindow * Done / FMath::Max(1, Total);
		if (State.ResultElapsed() < Due) break;
		auto* Toy = Vehicle.Passengers.Last().Get();
		if (!IsValid(Toy))
		{
			Vehicle.Passengers.Pop();
			continue;
		}
		const int32 Slot = FMath::Max(0, State.EscapedPlayers.IndexOfByKey(Toy->TBPS()));
		const FVector Feet = GuestSpot(Slot).GetLocation();
		const FVector Stand = Feet + FVector::UpVector * (Toy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.);
		const FBox CarBounds = Vehicle.Collision->Bounds.GetBox();
		const FVector ExitDirection = (Stand - CarBounds.GetCenter()).GetSafeNormal2D();
		const FVector Roof = FVector(CarBounds.GetCenter().X, CarBounds.GetCenter().Y, CarBounds.Max.Z);
		const FVector Takeoff = Roof + ExitDirection * 6. + FVector::UpVector * (Toy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.);
		if (!Vehicle.LeaveAt(Toy, Takeoff)) break;
		// Start at the car and cover the distance to this passenger's mark during the hop.
		constexpr float Flight = ATBGardenDrive::HopSeconds;
		const FVector Launch = (Stand - Takeoff) / Flight - FVector::UpVector * (.5f * Toy->GetCharacterMovement()->GetGravityZ() * Flight);
		Toy->LaunchCharacter(Launch, true, true);
		if (AController* Controller = Toy->GetController()) Controller->SetControlRotation(Vehicle.GetActorRotation());
	}
}
