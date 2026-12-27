// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GamePlay/Items/TBGardenDrive.h"

class ATBController;
class ATBGameState;
class ATBCharacter;
class APlayerState;

// 結果画面を各プレイヤーの視点で演出し、観戦対象を管理する。
class FTBResultView
{
public:
	explicit FTBResultView(ATBController& InOwner) : Owner(InOwner) {}

	bool IsRevealed() const { return bResultRevealed; }
	bool IsFading() const { return bResultFade; }
	bool IsSpectatingResults() const;
	bool HidesChat(const ATBGameState& State) const;
	TArray<ATBCharacter*> ResultViewCandidates() const;
	ATBCharacter* GetResultViewCharacter() const;
	void ViewNextResultPlayer(bool bInputBlocked, bool bPrevious);
	void UpdateResultView();
	float ResultPresentationElapsed(const ATBGameState& State) const;
	void EndResultPresentation();

private:
	ATBController& Owner;
	// 決着から覆いきるまでの演出を進める。結果の画面を映してよければtrue。
	bool UpdateResultPresentation(const class ATBGameState& State);
	void SetResultDarkness(float Darkness);
	TWeakObjectPtr<class ACameraActor> ResultCamera;
	bool bResultFade = false;
	bool bResultCut = false;
	bool bResultRevealed = false;
	FTBGardenView GardenView;
	// 室内の車演出で降車後の配置が届いたか、待機上限に達した時点の決着からの経過秒。
	float ResultPlacedAt = -1.f;
	bool IsCarResultPlacedHere(const class ATBGameState& State) const;
	// 観戦で選んだ勝者。毎フレーム選び直さず、いなくなるまで保つ。
	TWeakObjectPtr<APlayerState> ResultViewPlayer;
};
