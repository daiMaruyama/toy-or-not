// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "CoreTypes.h"

class ATBCharacter;
class UWorld;
class UTBRoundAchievements;

namespace TB
{
	enum class EToyGazeSource : uint8 { None, Direct, Mirror };

	void UpdateToyGaze(UWorld* World, UTBRoundAchievements& Achievements, float DeltaSeconds);
	void ObserveToy(ATBCharacter* Toy, ATBCharacter* Human, bool& bSeen, bool& bGazed);
	EToyGazeSource ClassifyToyGaze(ATBCharacter* Toy, ATBCharacter* Human);
}
