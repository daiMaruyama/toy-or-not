#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "TBLocalIllumination.generated.h"

class UPointLightComponent;

// Only active lights that change the gameplay lighting state belong here.
UCLASS()
class UTBLocalIllumination : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void SetActive(UPointLightComponent* Light, bool bActive);
	bool Illuminates(const FVector& Position, const AActor* Target) const;

private:
	TSet<TWeakObjectPtr<UPointLightComponent>> ActiveLights;
};
