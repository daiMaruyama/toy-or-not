// Copyright (c) 2026 Mochilist. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"
#include "PrimitiveComponentId.h"

struct FTBBookRoom;
struct FTBTidyRoom;

class APlayerController;
class APawn;
class ATBGameState;
class ACameraActor;

// 入場は10秒を基準に作り、試合の準備時間に合わせて再生速度を変える。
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

namespace TB::MomShot
{
	inline constexpr float OpenStart = .75f, OpenEnd = 1.f;
	inline constexpr float ReactionStart = 45.f / 24.f, FreeTimeStart = 78.f / 24.f;

	inline float DoorAngle(float Time)
	{
		// 開き切るまで加速し、ストッパーで跳ね返る。
		if (Time < OpenEnd)
			return 104.f * FMath::Square(FMath::Max(0.f, (Time - OpenStart) / (OpenEnd - OpenStart)));
		const float Since = Time - OpenEnd;
		return 96.f + 8.f * FMath::Cos(31.f * Since) * FMath::Exp(-7.f * Since);
	}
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

// 小物が消える瞬間に同じ位置できらめくよう、片付けの時刻を共有する。
namespace TB::TidyShot
{
	inline constexpr float PanStart = .2f, PanEnd = 6.15f, FreeTimeStart = 8.f;
	inline constexpr float StartYaw = -20.f, EndYaw = 21.f;
	inline constexpr float PanFOV = 75.f;
	inline constexpr float AimDistance = 600.f;

	const FTBTidyRoom& Room(const ATBGameState& State);
	inline float PropTime(int32 Index) { return FMath::Lerp(PanStart, PanEnd, (Index + 1.f) / 4.f); }
	void HidePackedProps(const ATBGameState& State, TSet<FPrimitiveComponentId>& Hidden);
	bool UpdateCamera(APlayerController& Player, const ATBGameState& State, TWeakObjectPtr<ACameraActor>& Camera, bool WasRevealed);
}
