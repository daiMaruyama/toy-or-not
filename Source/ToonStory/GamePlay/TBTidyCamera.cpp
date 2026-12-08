#include "Data/TBCinematicShots.h"
#include "Core/TBGameState.h"
#include "Core/TBLobbySettings.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

FTransform TB::TidyShot::PanOrigin(int32 StageId)
{
	if (!TBLobbySettings::IsResidentialStage(StageId)) return FTransform(ScanDirection.Rotation(), Corner);
	const FVector Eye = StageId == TBLobbySettings::MapleHouseStageId ? MapleCorner : ResidentialCorner;
	return FTransform((ResidentialPanAim - Eye).Rotation(), Eye);
}

bool TB::TidyShot::UpdateCamera(APlayerController& Player, const ATBGameState& State, TWeakObjectPtr<ACameraActor>& Camera, bool WasRevealed)
{
	const bool Revealed = State.IsResultRevealed();
	if (Revealed && WasRevealed && Camera.IsValid() && Player.GetViewTarget() == Camera.Get()) return true;
	const int32 StageId = TBLobbySettings::StageIndex(Player.GetWorld());
	const bool DemoRoom = StageId == TBLobbySettings::DemoStageId;
	const float Time = State.ResultElapsed();
	const float Return = FMath::SmoothStep(PanEnd, FreeTimeStart, Time);
	const bool Residential = TBLobbySettings::IsResidentialStage(StageId);
	const FTransform Origin = PanOrigin(StageId);
	const FVector PanEye = Origin.GetLocation();
	const FVector LandingEye = StageId == TBLobbySettings::MapleHouseStageId ? MapleFreeEye : Residential ? ResidentialFreeEye : DemoRoom ? DemoFreeTimeEye : FreeTimeEye;
	FRotator Scan = Origin.Rotator();
	Scan.Yaw += FMath::Lerp(StartYaw, EndYaw, FMath::SmoothStep(PanStart, PanEnd, Time));
	const FVector Eye = FMath::Lerp(PanEye, LandingEye, Return);
	const FVector Look = FMath::Lerp(PanEye + Scan.Vector() * AimDistance, Residential ? ResidentialFreeAim : (DemoRoom ? DemoFreeTimeAim : FreeTimeAim), Return);
	const FTransform Pose = FTransform((Look - Eye).Rotation(), Eye) * State.ResultShot;
	if (!Camera.IsValid())
	{
		Camera = Player.GetWorld()->SpawnActor<ACameraActor>();
		if (Camera.IsValid() && DemoRoom)
		{
			auto& Settings = Camera->GetCameraComponent()->PostProcessSettings;
			Settings.bOverride_AutoExposureBias = true;
			Settings.AutoExposureBias = DemoExposureBias;
			Settings.bOverride_BloomIntensity = true;
			Settings.BloomIntensity = DemoBloomIntensity;
			Settings.bOverride_ColorGamma = true;
			Settings.ColorGamma = FVector4(1.f, 1.f, 1.f, 1.12f);
		}
	}
	if (Camera.IsValid())
	{
		Camera->SetActorTransform(Pose);
		Camera->GetCameraComponent()->SetFieldOfView(FMath::Lerp(PanFOV, Residential ? ResidentialFreeFOV : FreeTimeFOV, Return));
		if (Player.GetViewTarget() != Camera.Get()) Player.SetViewTarget(Camera.Get());
		if (!WasRevealed && Revealed) Player.SetControlRotation(FRotator(0, Pose.Rotator().Yaw, 0));
	}
	return Revealed && Camera.IsValid();
}
