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
	static constexpr float DismountWindow = .85f;
	static float GateFlash(float Seconds);
	static float CameraFieldOfView(float Seconds);

	FTransform RoadPose(float Elapsed) const;
	FTransform CameraPose(float Elapsed) const;
	FTransform GuestSpot(int32 Index) const;
	bool HasStage() const;
	bool IsStageVisible() const;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	UPROPERTY(Transient)
	TObjectPtr<class ULevelStreamingDynamic> Stage;
};
