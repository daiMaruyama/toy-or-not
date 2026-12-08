// Copyright (c) 2026 Mamodou. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"

class APlayerController;
class APawn;
class ATBGameState;
class ACameraActor;

// Entrance playback is authored on a ten-second timeline. Match preparation can run at a different duration.
namespace TB::EntranceShot
{
	inline constexpr float AuthoredSeconds = 10.f;
	inline constexpr float PeekEnd = 4.f;
	inline constexpr float ApproachStart = PeekEnd - .8f;
	inline constexpr float ApproachEnd = PeekEnd + 3.5f;
	inline constexpr float HandoffStart = PeekEnd - .3f;
	inline constexpr float CameraFOV = 65.f;
	inline constexpr float RecordedPeekSeconds = 4.f;

	inline float Time(float PreparationProgress) { return PreparationProgress * AuthoredSeconds; }
}

namespace TB::BookShot
{
	inline constexpr float ShutterTime = .16f, FlashRise = .07f, FlashHold = .10f, FlashFall = .29f;
	inline constexpr float TurnStart = 1.65f, TurnEnd = 3.25f;
	inline constexpr float PullStart = TurnEnd + .16f, PullSeconds = 3.6f;
	inline constexpr float Duration = PullStart + PullSeconds, EmotePullSeconds = .65f;
	inline constexpr float BookFOV = 42.f, FreeFOV = 78.f;
	inline constexpr float EmotePitch = -19.f, EmoteYawOffset = 150.f;

	float MovementYaw(const APawn& Pawn);

	struct FRoom
	{
		FVector Tabletop;
		float Yaw;
		FVector Floor;
		float TableSide;

		FTransform TablePose() const { return FTransform(FRotator(0, Yaw, 0), Tabletop); }
		FTransform FloorPose() const { return FTransform(FRotator(0, Yaw, 0), Floor); }
		FVector FreeAim() const { return FloorPose().TransformPosition(FVector(15, -32 * TableSide, 66)); }
		FTransform FreeView() const
		{
			const FVector Eye = FloorPose().TransformPosition(FVector(-230, -20 * TableSide, 158));
			return FTransform((FreeAim() - Eye).Rotation(), Eye);
		}
	};
	const FRoom* FindRoom(const UWorld* World);

	inline float FlashOpacity(float SinceShutter)
	{
		return FMath::SmoothStep(0.f, FlashRise, SinceShutter) *
		    (1.f - FMath::SmoothStep(FlashRise + FlashHold, FlashRise + FlashHold + FlashFall, SinceShutter));
	}
}

// Camera positions and sparkle rays are relative to the same floor mark.
namespace TB::TidyShot
{
	inline const FVector HouseFloorMark(46, 290, 23);
	inline const FTransform MapleLivingRoom(FRotator(0, 180, 0), FVector(-2133, 10010, 324));
	inline const FTransform CornerBedroom(FVector(630, -550, 24));
	inline const FTransform AtticRug(FRotator(0, 180, 0), FVector(-2037, 10444, 583));
	inline const FVector ResidentialCorner(-158, -185, 153), ResidentialFreeEye(-145, -222, 143);
	// Keep the lens inside the Maple upstairs room, clear of its partition by the TV.
	inline const FVector MapleCorner(234, -95, 156), MapleFreeEye(213, -112, 148);
	inline const FVector ResidentialPanAim(0, 0, 68), ResidentialFreeAim(0, 0, 62);
	inline constexpr float ResidentialFreeFOV = 84.f;
	// The Demo+ carpet faces the fireplace. Rotate the entire shot, including the winners' marks.
	inline const FTransform DemoCarpet(FRotator(0, -56, 0), FVector(35, 250, -5));
	// Demo+ uses manual physical-camera exposure at +15 EV. Retain the window detail during the pan.
	inline const FVector DemoFreeTimeEye(305, -209, 190);
	inline const FVector DemoFreeTimeAim(-7, 0, 73);
	inline constexpr float DemoExposureBias = 14.25f;
	inline constexpr float DemoBloomIntensity = .15f;
	inline const FVector Corner(280, -402, 237);
	inline const FVector ScanDirection(-331, 497, -166);
	inline const FVector FreeTimeEye(189, -398, 152);
	inline const FVector FreeTimeAim(-26, -60, 54);
	inline constexpr float PanStart = .2f, PanEnd = 6.15f, FreeTimeStart = 8.f;
	inline constexpr float StartYaw = -20.f, EndYaw = 21.f;
	inline constexpr float PanFOV = 75.f, FreeTimeFOV = 68.f;
	inline constexpr float AimDistance = 600.f;

	FTransform PanOrigin(int32 StageId);
	bool UpdateCamera(APlayerController& Player, const ATBGameState& State, TWeakObjectPtr<ACameraActor>& Camera, bool WasRevealed);
}
