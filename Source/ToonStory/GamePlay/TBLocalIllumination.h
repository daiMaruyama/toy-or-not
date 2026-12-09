// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "TBLocalIllumination.generated.h"

class UPointLightComponent;

// 暗さの判定を変える、点灯中のライトだけを登録する。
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
