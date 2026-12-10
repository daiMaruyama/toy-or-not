// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
class AActor;
class ATBCharacter;

struct FTBInteractionTarget
{
	AActor* Actor = nullptr;
	FName ActionId;
	bool bUncarryableToy = false;
};

namespace TB
{
	inline const FName DecorativeToyTag(TEXT("TB.DecorativeToy"));
	// Rank eligible targets by aim and distance. A grabbable toy takes priority over a lookalike.
	FTBInteractionTarget FindInteractionTarget(ATBCharacter* Character);
}
