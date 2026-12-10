// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
class AActor;
class APawn;
class ATBCharacter;

struct FTBInteractionTarget
{
	AActor* Actor = nullptr;
	FName ActionId;
	bool bUncarryableToy = false;

	// アイテム操作または誤認通知として入力を処理したら true。
	bool HandleItemInteraction(ATBCharacter& Character) const;
};

namespace TB
{
	inline const FName DecorativeToyTag(TEXT("TB.DecorativeToy"));
	// 操作可能な対象を優先し、同じ優先度の中で照準と距離を比べる。
	FTBInteractionTarget FindInteractionTarget(ATBCharacter* Character);
	bool IsWrongToyNoticeObsolete(const FString& Notice, const APawn* Pawn);
}
