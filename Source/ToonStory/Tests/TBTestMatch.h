// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Core/TBGameState.h"
#include "Core/TBController.h"
#include "Core/TBPlayerState.h"
#include "UI/Loading/TBLoadingScreenSubsystem.h"

namespace TBTest
{
	inline constexpr float ResidentialMirrorEyeDistanceCm = 95.f;

	// 準備の済んだ試合中にして、抜けるときに元へ戻す。
	// Phaseだけ入れると、準備の情報が無いので準備中扱いになり、キャラが動けない。
	// 戻さないと、ロビーなのに準備の期限が有効という状態が、後のテストへ流れる。
	// 待機コマンドの途中で使うときは、TOptionalでコマンドのメンバーに持たせ、毎フレームHoldする。
	class FPlayingScope
	{
	public:
		// InEndTimeを渡すと、EndTimeもその値にして、抜けるときに戻す。
		explicit FPlayingScope(ATBGameState& InState, TOptional<double> InEndTime = {})
		    : State(&InState), Phase(InState.Phase), Preparation(InState.HidePreparation), EndTime(InState.EndTime)
		{
			Hold(InEndTime);
		}
		FPlayingScope(const FPlayingScope&) = delete;
		FPlayingScope& operator=(const FPlayingScope&) = delete;
		~FPlayingScope()
		{
			if (ATBGameState* Live = State.Get())
			{
				Live->Phase = Phase;
				Live->HidePreparation = Preparation;
				if (bRestoreEndTime) Live->EndTime = EndTime;
			}
		}
		// ゲーム側が試合を終わらせるテストで、毎フレーム試合中へ戻す。元の値は控えたまま。
		void Hold(TOptional<double> InEndTime = {})
		{
			ATBGameState* Live = State.Get();
			if (!Live) return;
			Live->Phase = ETBPhase::Playing;
			Live->HidePreparation.bValid = true;
			Live->HidePreparation.bHiding = false;
			if (InEndTime.IsSet())
			{
				Live->EndTime = InEndTime.GetValue();
				bRestoreEndTime = true;
			}
		}

	private:
		TWeakObjectPtr<ATBGameState> State;
		ETBPhase Phase;
		FTBHidePreparation Preparation;
		double EndTime;
		bool bRestoreEndTime = false;
	};

	// 戻さない版。ゲーム側が最後にロビーへ戻すテストだけで使う（戻すと、ゲームが戻した状態を壊す）。
	inline void BeginPlaying(ATBGameState& State)
	{
		State.Phase = ETBPhase::Playing;
		State.HidePreparation.bValid = true;
		State.HidePreparation.bHiding = false;
	}

	// ロード画面の幕が覆っている間は、準備・メニュー・移動などのキーをゲームが受け付けない。
	// 待機コマンドの Update の頭で呼び、true なら、フレームを進めずに幕が開くのを待つ。
	// 試合への切り替え（フェーズの変化）は幕を一定時間かぶせるので、フェーズを書き換えるテストでは必要。
	// 幕が開かないまま待ち続けるのを避けるため、上限を過ぎたら false を返して先へ進める（検査は落ちる）。
	inline bool WaitForCurtain(const ATBController& PC, double& WaitStart, double LimitSeconds = 10.0)
	{
		if (!UTBLoadingScreenSubsystem::IsCovering(PC.GetGameInstance()))
		{
			WaitStart = -1;
			return false;
		}
		const double Now = FPlatformTime::Seconds();
		if (WaitStart < 0) WaitStart = Now;
		return Now - WaitStart < LimitSeconds;
	}

	// 試合中の本人の陣営を決める。陣営を持つ人は、役の通知（ClientPreparationRole）で準備の演出を見たことになり、
	// ロード画面の幕が覆わない。陣営の無い人や、演出を見ていない人は、試合中でも幕が覆う（ゲームの仕様）。
	// 同じ値を State の準備の回にも入れる（準備の回は、FPlayingScope が抜けるときに戻す）。
	inline void SetViewerTeam(ATBController& PC, ATBGameState& State, ETBTeam Team)
	{
		if (auto* Info = PC.GetPlayerState<ATBPlayerState>()) Info->Team = Team;
		// 回は毎回新しい番号にする。前のテストが残した「演出が済んだ回」と同じだと、幕が覆ったままになる。
		static uint32 NextRound = 1000;
		const uint32 Round = Team == ETBTeam::None ? 0 : ++NextRound;
		State.HidePreparation.Round = Round;
		PC.ClientPreparationRole(Round, Team);
	}

	// 陣営を元へ戻す。先に準備の回を元へ戻してから呼ぶ（新しい回は作らない）。
	inline void RestoreViewerTeam(ATBController& PC, const ATBGameState& State, ETBTeam Team)
	{
		if (auto* Info = PC.GetPlayerState<ATBPlayerState>()) Info->Team = Team;
		PC.ClientPreparationRole(State.HidePreparation.Round, Team);
	}
}
