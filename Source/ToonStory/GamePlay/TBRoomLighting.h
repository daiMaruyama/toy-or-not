// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TBRoomLighting.generated.h"

class UBoxComponent;
class ALight;
class ULevel;
class ULightComponent;
class UMaterialInstanceDynamic;

USTRUCT()
struct FTBRoomFixtureEmission
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	TMap<FName, float> LitValues;
};

/** Explicit room bounds and server-owned lighting. Unassigned space keeps the original gaze rules. */
UCLASS()
class TOONSTORY_API ATBRoomLighting : public AActor
{
	GENERATED_BODY()
public:
	ATBRoomLighting();
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Room")
	TObjectPtr<UBoxComponent> Bounds;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Room")
	bool bInitiallyLightsOn = true;
	UPROPERTY(ReplicatedUsing = OnRep_LightsOn, BlueprintReadOnly, Category = "Room")
	bool bLightsOn = true;
	// Each light should belong to exactly one room. Use Movable local lights.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Room")
	TArray<TObjectPtr<ALight>> Lights;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Room")
	void SetLightsOn(bool bOn);
	void ResetLighting();
	static void TurnOnAll(UWorld* World);
	/** ステージ読み込み時に個別の照射範囲を調整し、対象ライトの距離フェードを設定する。 */
	static void ApplyStageLightRanges(ULevel& Level);
	bool Contains(const FVector& Position) const;
	// Overlapping volumes use the most restrictive rule: a lit room always wins.
	static bool ProtectsFromGaze(const UWorld* World, const FVector& ToyPosition, const FVector& HumanPosition,
	    const AActor* IlluminatedActor = nullptr);
	UFUNCTION()
	void OnRep_LightsOn();

private:
	// Fixture meshes and any built-in local lights, assigned in the same level as this room.
	UPROPERTY(EditInstanceOnly, Category = "Room")
	TArray<TObjectPtr<AActor>> Fixtures;

	UPROPERTY(Transient)
	TArray<FTBRoomFixtureEmission> FixtureEmissions;

	TArray<TWeakObjectPtr<ULightComponent>> FixtureLights;

	void InitializeFixtures();
};
