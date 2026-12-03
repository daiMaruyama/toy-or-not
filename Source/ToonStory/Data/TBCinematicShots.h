// Copyright (c) 2026 Mamodou. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"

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
	inline constexpr float Duration = 5.f;
	inline constexpr float TurnStart = 1.65f, TurnEnd = 3.25f;
}

// Camera positions and sparkle rays are relative to the same floor mark.
namespace TB::TidyShot
{
	inline const FVector HouseFloorMark(46, 290, 23);
	inline const FVector Corner(280, -402, 237);
	inline const FVector ScanDirection(-331, 497, -166);
	inline const FVector FreeTimeEye(189, -398, 152);
	inline const FVector FreeTimeAim(-26, -60, 54);
	inline constexpr float PanStart = .2f, PanEnd = 6.15f, FreeTimeStart = 8.f;
	inline constexpr float StartYaw = -20.f, EndYaw = 21.f;
	inline constexpr float PanFOV = 75.f, FreeTimeFOV = 68.f;
	inline constexpr float AimDistance = 600.f;
}
