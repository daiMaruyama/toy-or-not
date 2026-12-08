// Copyright (c) 2026 Mamodou. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"

struct FTBBookRoom;
struct FTBTidyRoom;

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
	inline constexpr float EmotePullSeconds = .65f;
	inline constexpr float BookFOV = 42.f, FreeFOV = 78.f;
	inline constexpr float EmotePitch = -19.f, EmoteYawOffset = 150.f;

	float MovementYaw(const APawn& Pawn);

	const FTBBookRoom* FindRoom(const UWorld* World);

	inline float FlashOpacity(float SinceShutter)
	{
		return FMath::SmoothStep(0.f, FlashRise, SinceShutter) *
		    (1.f - FMath::SmoothStep(FlashRise + FlashHold, FlashRise + FlashHold + FlashFall, SinceShutter));
	}
}

// Camera positions and sparkle rays are relative to the same floor mark.
namespace TB::TidyShot
{
	inline constexpr float PanStart = .2f, PanEnd = 6.15f, FreeTimeStart = 8.f;
	inline constexpr float StartYaw = -20.f, EndYaw = 21.f;
	inline constexpr float PanFOV = 75.f;
	inline constexpr float AimDistance = 600.f;

	const FTBTidyRoom& Room(int32 StageId);
	bool UpdateCamera(APlayerController& Player, const ATBGameState& State, TWeakObjectPtr<ACameraActor>& Camera, bool WasRevealed);
}
