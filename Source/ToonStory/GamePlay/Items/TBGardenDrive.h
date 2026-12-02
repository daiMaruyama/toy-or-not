#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TBGardenDrive.generated.h"

/** 門を抜けたカット専用の庭。サーバーで生成し、各参加者に同じ床と景色を用意する。 */
UCLASS()
class TOONSTORY_API ATBGardenDrive : public AActor
{
	GENERATED_BODY()
public:
	ATBGardenDrive();
	static constexpr float GateCut = .8f;
	static constexpr float ParkTime = 3.5f;
	static constexpr float FreeTime = 5.f;

	FTransform RoadPose(float Elapsed) const;
	FTransform CameraPose(float Elapsed) const;
	FTransform GuestSpot(int32 Index) const;
	virtual void BeginPlay() override;
private:
	UPROPERTY()
	TObjectPtr<class UStaticMesh> Cube;
	UPROPERTY()
	TObjectPtr<class UStaticMesh> Sphere;
	UPROPERTY()
	TObjectPtr<class UStaticMesh> Flower;
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> Paint;
};
