// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"

class APlayerController;

namespace TB
{
	/** 自分のマイクの今の音量（0〜1）。取れないときは未設定。取り方を足すときはcppだけを変える。 */
	TOONSTORY_API TOptional<float> LocalMicLevel(const APlayerController& Controller);
}
