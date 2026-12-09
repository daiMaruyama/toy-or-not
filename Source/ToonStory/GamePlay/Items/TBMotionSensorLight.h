// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GamePlay/Items/TBCarryableItem.h"
#include "TBMotionSensorLight.generated.h"

class UPointLightComponent;
class UTBMotionSensorLightData;

UCLASS(Blueprintable, meta=(DisplayName="人感センサーライト"))
class TOONSTORY_API ATBMotionSensorLight : public ATBCarryableItem
{
	GENERATED_BODY()

public:
	ATBMotionSensorLight();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="人感センサーライト")
	TObjectPtr<UPointLightComponent> PointLight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="人感センサーライト")
	TSoftObjectPtr<UTBMotionSensorLightData> SensorData;

protected:
	virtual void OnPickedUp() override;
	virtual void OnPlaced() override;

private:
	const UTBMotionSensorLightData& Data() const;
	bool Reaches(const FVector& Position, const AActor* Target) const;
	void Scan();
	void SetLit(bool bOn);

	UFUNCTION()
	void OnRep_Lit();
	UPROPERTY(ReplicatedUsing=OnRep_Lit)
	bool bLit = false;
	UPROPERTY(Transient)
	TObjectPtr<UTBMotionSensorLightData> LoadedData;
	FTimerHandle ScanTimer;
	double ArmedAt = 0;
	double LitUntil = 0;
};
