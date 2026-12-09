// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBHUD.h"
#include "Audio/TBAudioSubsystem.h"
#include "Character/TBCharacter.h"
#include "Core/TBController.h"
#include "Core/TBPlayerState.h"
#include "Data/TBRuleData.h"
#include "GamePlay/TBRuleMath.h"
#include "Engine/Canvas.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "UI/TBHudGazeShade.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

namespace
{
	// A rounded two-beat envelope, with no discontinuity when the cycle wraps.
	float HeartbeatPulse(float Phase)
	{
		auto Beat = [Phase](float Center, float Radius)
		{
			const float T = FMath::Clamp(1.f - FMath::Abs(Phase - Center) / Radius, 0.f, 1.f);
			return T * T * (3.f - 2.f * T);
		};
		return Beat(.16f, .16f) + .55f * Beat(.43f, .13f);
	}
}

// 見られ方はおもちゃ本人のPCにしか届かないので、相手の画面には何も出ない。
void ATBHUD::DrawGazeEffects(ATBController& Controller)
{
	const float Short = FMath::Min(Canvas->ClipX, Canvas->ClipY);
	const float DeltaSeconds = GetWorld()->GetDeltaSeconds();
	auto* Pawn = Controller.GetPawn<ATBCharacter>();
	const auto* Player = Controller.GetPlayerState<ATBPlayerState>();
	const bool Toy = Pawn && Player && Player->Team == ETBTeam::Toy;
	// A different pawn or role must not inherit the previous toy's peripheral effect.
	if (GazeEffectPawn.Get() != Pawn || !Toy)
	{
		GazeEffectPawn = Pawn;
		GazeShadow = GazePulsePhase = 0.f;
		bWasCaught = false;
	}
	// 色と濃さはルールデータの「凝視|演出」で変えられる。
	const auto& Rules = TB::Rules().Gaze;
	using TBRuleMath::EGazeState;
	EGazeState State = EGazeState::None;
	if (Toy)
	{
		State = Pawn->IsGazeFrozen() ? EGazeState::Frozen
		        : Pawn->IsGazed()    ? EGazeState::Gazed
		        : Pawn->IsSeen()     ? EGazeState::Seen
		                             : EGazeState::None;
	}
	// 凝視は0.3秒と短く、通信の間隔しだいで「止まっている」から届くこともあるので、どちらに入っても一度だけ鳴らす。
	const bool Gazed = State == EGazeState::Gazed;
	const bool Caught = Gazed || State == EGazeState::Frozen;
	if (Caught && !bWasCaught)
	{
		GazePulsePhase = 0.f;
		if (auto* Audio = GetGameInstance()->GetSubsystem<UTBAudioSubsystem>())
		{
			Audio->PlaySoundEvent(ETBSoundEvent::GazeAlert);
		}
	}
	bWasCaught = Caught;
	// おもちゃ: 文字を出さず、周辺の影の二拍の収縮で緊張を伝える。
	// The caught toy's camera takes over with a neutral vignette. Let the warm
	// two-beat shadow fade as the scene loses colour, including at the corners.
	const float TargetShadow = State == EGazeState::Frozen ? 0.f : TBRuleMath::GazeShadowTarget(State);
	GazeShadow = TBRuleMath::AdvanceShade(GazeShadow, TargetShadow, DeltaSeconds,
	                                      Gazed ? .12f : .5f, .4f);
	if (GazeShadow > 0.f)
	{
		const float Tension = FMath::Clamp(GazeShadow * 2.f - 1.f, 0.f, 1.f);
		GazePulsePhase = FMath::Fmod(
		    GazePulsePhase + FMath::Max(0.f, DeltaSeconds) * FMath::Lerp(.85f, 1.25f, Tension), 1.f);
		const float Pulse = HeartbeatPulse(GazePulsePhase);
		// 見られているとき（濃さ0.5）の色から、凝視されて寄りきったとき（1）の色へ移す。
		const FLinearColor Color = FMath::Lerp(Rules.SeenShadowColor, Rules.GazedShadowColor, Tension);
		ShowEdgeShade(Color, Short * .4f * GazeShadow * (.92f + .08f * Pulse),
		              FMath::Min(1.f, GazeShadow * 1.4f) * .85f * (.78f + .22f * Pulse) * Rules.ToyShadowStrength);
	}
	else
	{
		GazePulsePhase = 0.f;
	}
	// 人間: 白い線を重ねず、カメラのズームと滑らかな周辺の影で集中感を出す。
	if (Pawn && Pawn->IsHuman())
	{
		const float Zoom = FMath::SmoothStep(0.f, 1.f, Pawn->GetGazeZoom());
		if (Zoom > 0.f)
		{
			ShowEdgeShade(Rules.HumanEdgeColor, Short * .38f * Zoom, .86f * Zoom * Rules.HumanEdgeStrength);
		}
	}
}

// 4 辺の影は WBP_HudGazeShade。幅は Canvas のピクセルで決めたので、ウィジェットの単位（DPI で割った大きさ）に直して渡す。
void ATBHUD::ShowEdgeShade(FLinearColor Color, float Thickness, float Alpha)
{
	if (Thickness <= 0.f || Alpha <= 0.f) return;
	if (UTBHudGazeShade* Shade = EnsureGazeShadeWidget())
	{
		const float ToLocal = 1.f / FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), .01f);
		Shade->Show(Color, Thickness * ToLocal, Alpha);
		bGazeShadeWanted = true;
	}
}

UTBHudGazeShade* ATBHUD::EnsureGazeShadeWidget()
{
	if (GazeShadeWidget) return GazeShadeWidget;
	if (bGazeShadeWidgetFailed) return nullptr;
	GazeShadeWidget = UTBHudGazeShade::Create(GetOwningPlayerController());
	if (!GazeShadeWidget)
	{
		bGazeShadeWidgetFailed = true;
		return nullptr;
	}
	// Canvas と同じく黒帯の内側に置く。HUD の札より下、全画面の黒（-10）より上。-1 は「いちばん上」の意味になるので使わない。
	GazeShadeWidget->AddToPlayerScreen(-5);
	return GazeShadeWidget;
}
