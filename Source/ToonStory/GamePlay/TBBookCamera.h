#pragma once
#include "Camera/CameraActor.h"
#include "TBBookCamera.generated.h"

namespace TB::BookShot { struct FRoom; }

/** Private, full-resolution tabletop shot with a working spine and a view-specific printed spread. */
UCLASS()
class ATBBookCamera : public ACameraActor
{
	GENERATED_BODY()
public:
	ATBBookCamera();
	void Print(class UTexture* Photograph, bool English);
	void Pose(float Seconds);
	static bool HoldFinalView(APlayerController& Player, TWeakObjectPtr<ACameraActor>& Camera);
	void PlaceOnTable(const TB::BookShot::FRoom& Room);
	bool IsFramingRoom() const { return bFramingRoom; }
	class UMaterialInstanceDynamic* PrintedPage() const;
private:
	const TB::BookShot::FRoom* StageRoom = nullptr;
	bool bFramingRoom = false;
	UPROPERTY() TObjectPtr<USceneComponent> Hinge;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> LeftPage;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> RightPage;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Cover;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Table;
	UPROPERTY() TObjectPtr<class UMaterialInterface> Surface;
	UPROPERTY() TObjectPtr<class UTexture2D> Paper;
	UPROPERTY() TObjectPtr<class UTexture2D> PaperEN;
	UPROPERTY() TObjectPtr<class UTexture2D> Cloth;
	UPROPERTY() TObjectPtr<class UTexture2D> ClothEN;
	UPROPERTY() TObjectPtr<class UTexture2D> Oak;
};
