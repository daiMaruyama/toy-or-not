// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "TBToyPresentation.h"

// Character collision and authored placement validation share these dimensions (cm).
namespace TBCharacterGeometry
{
	inline constexpr float HumanRadius = 26.f;
	inline constexpr float HumanHalfHeight = 65.f;
	inline constexpr float HumanCrouchedHalfHeight = 42.f;
	inline constexpr float ToyRadius = 10.f * TBToyPresentation::SizeScale;
	inline constexpr float ToyHalfHeight = 13.f * TBToyPresentation::SizeScale;
	// カプセルの中心から目（カメラ）までの高さ。
	inline constexpr float HumanEyeHeight = 42.f;
	inline constexpr float HumanCrouchedEyeHeight = 26.f;
	inline constexpr float ToyEyeHeight = 7.f * TBToyPresentation::SizeScale;
}
