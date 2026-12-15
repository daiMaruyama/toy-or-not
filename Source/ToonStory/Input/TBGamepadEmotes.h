// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"

class ATBCharacter;
class ATBController;
struct FTBGuideLine;

/** 十字キー上の長押しから、候補選択・取り消し・確定までをプレイヤーごとに管理する。 */
class FTBGamepadEmotes
{
public:
	void Tick(ATBController& Controller, TArray<FTBGuideLine>& Choices);
	bool HandleShortcut(const FKey& Key, ATBCharacter* Character);
	int32 Selection() const { return Selected; }

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FTBGamepadEmoteCheck;
#endif
	void Update(ATBCharacter& Character, const TArray<FTBGuideLine>& Choices, float HeldSeconds, float StickY, bool bReleased);
	int32 Selected = INDEX_NONE;
	bool bCanceled = false;
	bool bTilted = false;
};
