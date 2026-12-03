#pragma once
#include "Camera/CameraActor.h"
#include "TBEntranceCamera.generated.h"

class ATBHumanEntrance;

/** A non-replicated performance viewed only by the human who owns this shot. */
UCLASS()
class ATBEntranceCamera : public ACameraActor
{
	GENERATED_BODY()
public:
	ATBEntranceCamera();
	void Stage(const ATBHumanEntrance& Entrance);
	void Pose(float Seconds, FVector& Eye, FRotator& Look, float& FOV);
	void HideOriginalDoor(TSet<FPrimitiveComponentId>& Hidden) const;
private:
	UPROPERTY() TObjectPtr<class USkeletalMeshComponent> Bear;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Leaf;
	UPROPERTY() TObjectPtr<class UAnimSequence> Run;
	UPROPERTY() TObjectPtr<class UPointLightComponent> Fill;
	TArray<TWeakObjectPtr<class UPrimitiveComponent>> Original;
	FTransform Closed;
	FVector Along, Toward;
	float Width = 100.f;
};
