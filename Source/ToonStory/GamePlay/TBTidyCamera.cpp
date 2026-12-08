#include "Data/TBCinematicShots.h"
#include "Data/TBPresentationData.h"
#include "Core/TBGameState.h"
#include "Core/TBLobbySettings.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

const FTBTidyRoom& TB::TidyShot::Room(int32 StageId)
{
	static const FTBTidyRoom Default;
	const auto* Stage = TB::PresentationData().StageFraming.Find(StageId);
	return Stage ? Stage->Tidy : Default;
}

bool TB::TidyShot::UpdateCamera(APlayerController& Player, const ATBGameState& State, TWeakObjectPtr<ACameraActor>& Camera, bool WasRevealed)
{
	const bool Revealed = State.IsResultRevealed();
	if (Revealed && WasRevealed && Camera.IsValid() && Player.GetViewTarget() == Camera.Get()) return true;
	const auto& Shot = Room(TBLobbySettings::StageIndex(Player.GetWorld()));
	const float Time = State.ResultElapsed();
	const float Return = FMath::SmoothStep(PanEnd, FreeTimeStart, Time);
	const FTransform Origin = Shot.PanOrigin();
	const FVector PanEye = Origin.GetLocation();
	FRotator Scan = Origin.Rotator();
	Scan.Yaw += FMath::Lerp(StartYaw, EndYaw, FMath::SmoothStep(PanStart, PanEnd, Time));
	const FVector Eye = FMath::Lerp(PanEye, Shot.FreeEye, Return);
	const FVector Look = FMath::Lerp(PanEye + Scan.Vector() * AimDistance, Shot.FreeTarget, Return);
	const FTransform Pose = FTransform((Look - Eye).Rotation(), Eye) * State.ResultShot;
	if (!Camera.IsValid())
	{
		Camera = Player.GetWorld()->SpawnActor<ACameraActor>();
		if (Camera.IsValid() && Shot.bOverrideExposure)
		{
			auto& Settings = Camera->GetCameraComponent()->PostProcessSettings;
			Settings.bOverride_AutoExposureBias = true;
			Settings.AutoExposureBias = Shot.ExposureBias;
			Settings.bOverride_BloomIntensity = true;
			Settings.BloomIntensity = Shot.Bloom;
			Settings.bOverride_ColorGamma = true;
			Settings.ColorGamma = FVector4(1.f, 1.f, 1.f, 1.12f);
		}
	}
	if (Camera.IsValid())
	{
		Camera->SetActorTransform(Pose);
		Camera->GetCameraComponent()->SetFieldOfView(FMath::Lerp(PanFOV, Shot.FreeFOV, Return));
		if (Player.GetViewTarget() != Camera.Get()) Player.SetViewTarget(Camera.Get());
		if (!WasRevealed && Revealed) Player.SetControlRotation(FRotator(0, Pose.Rotator().Yaw, 0));
	}
	return Revealed && Camera.IsValid();
}
