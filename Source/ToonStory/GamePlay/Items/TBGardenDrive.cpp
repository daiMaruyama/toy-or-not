// Copyright (c) 2026 Mochilist. All Rights Reserved.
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
#include "Engine/Level.h"
#include "Engine/TriggerBox.h"

namespace
{
	// 車は玄関の階段の先から走り始め、芝生に沿った歩道に停車する。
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
	// 室内マップの露出設定に左右されず、走行と自由時間で同じ明るさにする。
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
	// おもちゃ箱と同様に、景色の読み込み中もサーバー側に歩ける範囲を確保する。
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
	// 芝生に沿って進み、停車位置に近づくほど減速する。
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
	// 車越しに私道と柵を映し、降車後もカメラを同じ側に保つ。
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
	// サーバーとクライアントで同じレベルを識別できるよう、インスタンス名をそろえる。
	const FString InstanceName(TEXT("TB_GardenExit_Instance"));
	ULevelStreamingDynamic::FLoadLevelInstanceParams Params(GetWorld(), TEXT("/Game/Maps/GardenExit/TB_MapleFrontWalk"), GetActorTransform());
	Params.OptionalLevelNameOverride = &InstanceName;
	Params.bAllowReuseExitingLevelStreaming = true;
	Stage = ULevelStreamingDynamic::LoadLevelInstance(Params, bSuccess);
	if (!bSuccess)
	{
		UE_LOG(LogTemp, Warning, TEXT("Could not load the garden exit stage"));
	}
	else if (Stage)
	{
		Stage->OnLevelShown.AddUniqueDynamic(this, &ATBGardenDrive::ApplyBoundaryMarks);
		if (Stage->IsLevelVisible()) ApplyBoundaryMarks();
		if (GetNetMode() == NM_DedicatedServer) return;
		// 点火中に、最初のカメラ位置に必要なテクスチャを優先して読み込む。
		IStreamingManager::Get().AddViewLocation(CameraPose(0.f).GetLocation(), 1.f, false, FreeTime);
	}
}

void ATBGardenDrive::ApplyBoundaryMarks()
{
	const ULevel* Level = Stage ? Stage->GetLoadedLevel() : nullptr;
	if (!Level) return;
	// 読み込み中も床と壁は有効にしておき、表示できた時点で前庭の編集用ボックスに合わせる。
	TInlineComponentArray<UBoxComponent*> Walls(this);
	for (AActor* Actor : Level->Actors)
	{
		const auto* Mark = Cast<ATriggerBox>(Actor);
		if (!Mark || !Mark->ActorHasTag(TEXT("TB.Garden.Boundary"))) continue;
		const auto* Shape = Cast<UBoxComponent>(Mark->GetCollisionComponent());
		if (!Shape) continue;
		for (UBoxComponent* Wall : Walls)
			if (Mark->ActorHasTag(Wall->GetFName()))
			{
				Wall->SetWorldTransform(Shape->GetComponentTransform());
				Wall->SetBoxExtent(Shape->GetUnscaledBoxExtent());
				break;
			}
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
		// 車と乗員が歩道へ移動する間、最後の室内の構図を保つ。
		if (Camera.IsValid() && Player.PlayerCameraManager)
		{
			const auto& LastView = Player.PlayerCameraManager->GetCameraCacheView();
			Camera->SetActorLocationAndRotation(LastView.Location, LastView.Rotation);
			Camera->GetCameraComponent()->SetFieldOfView(LastView.FOV);
			Player.SetViewTarget(Camera.Get());
		}
	}
	const bool bInside = Seconds < ATBGardenDrive::GateCoverSeconds || bWaitingForWalk;
	// 庭が遅れた端末は室内の出口に戻し、景色が揃ったフレームで歩道へ切り替える。
	const bool bSceneChanged = StageVisible != bShowingGarden;
	if (!bInside && (RevealAt < 0.f || bSceneChanged))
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
		if (!Fixed || !bFixed || bSceneChanged || Player.GetViewTarget() != Camera.Get())
		{
			Camera->SetActorTransform(StageVisible ? Garden->CameraPose(Seconds) : State.ResultShot);
			Camera->GetCameraComponent()->SetFieldOfView(ATBGardenDrive::CameraFieldOfView(Seconds));
		}
		bFixed = Fixed;
		bShowingGarden = StageVisible;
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
	// 満車やサーバー更新の遅れがあっても、同じ時間内に順番に降ろす。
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
		// 車の上から飛び出し、着地時刻に各乗員の足元の目印に届く速度を求める。
		constexpr float Flight = ATBGardenDrive::HopSeconds;
		const FVector Launch = (Stand - Takeoff) / Flight - FVector::UpVector * (.5f * Toy->GetCharacterMovement()->GetGravityZ() * Flight);
		Toy->LaunchCharacter(Launch, true, true);
		if (AController* Controller = Toy->GetController()) Controller->SetControlRotation(Vehicle.GetActorRotation());
	}
}
