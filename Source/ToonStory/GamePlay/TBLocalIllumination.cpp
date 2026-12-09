// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "GamePlay/TBLocalIllumination.h"
#include "Components/PointLightComponent.h"
#include "Core/TBGameHelpers.h"

void UTBLocalIllumination::SetActive(UPointLightComponent* Light, bool bActive)
{
	if (!Light) return;
	const TWeakObjectPtr<UPointLightComponent> Key(Light);
	if (bActive) ActiveLights.Add(Key);
	else ActiveLights.Remove(Key);
}

bool UTBLocalIllumination::Illuminates(const FVector& Position, const AActor* Target) const
{
	for (const auto& Entry : ActiveLights)
	{
		const auto* Light = Entry.Get();
		const auto* Owner = Light ? Light->GetOwner() : nullptr;
		if (!IsValid(Owner)) continue;
		const FVector Origin = Light->GetComponentLocation();
		if (FVector::DistSquared(Origin, Position) <= FMath::Square(Light->AttenuationRadius) &&
		    TB::ClearPath(Owner, Target, Origin, Position)) return true;
	}
	return false;
}
