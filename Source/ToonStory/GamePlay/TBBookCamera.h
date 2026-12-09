// Copyright (c) 2026 Mochilist. All Rights Reserved.
#pragma once
#include "Camera/CameraActor.h"
#include "Data/TBPresentationData.h"
#include "TBBookCamera.generated.h"

/** プレイヤーごとの写真を見開きに印刷し、背を軸に表紙を閉じるカメラ。 */
UCLASS(Blueprintable)
class ATBBookCamera : public ACameraActor
{
	GENERATED_BODY()
public:
	ATBBookCamera();
	virtual void PostInitializeComponents() override;
	void Print(class UTexture* Photograph, bool English);
	void Pose(float Seconds);
	static bool HoldFinalView(APlayerController& Player, TWeakObjectPtr<ACameraActor>& Camera);
	void PlaceOnTable(const FTBBookRoom& Room);
	bool IsFramingRoom() const { return bFramingRoom; }
	class UMaterialInstanceDynamic* PrintedPage() const;
private:
	TOptional<FTBBookRoom> StageRoom;
	bool bFramingRoom = false;
	UPROPERTY() TObjectPtr<USceneComponent> Hinge;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> LeftPage;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> RightPage;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Cover;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Table;

	UPROPERTY(EditDefaultsOnly, Category = "本の印刷") TObjectPtr<class UTexture2D> Paper;
	UPROPERTY(EditDefaultsOnly, Category = "本の印刷") TObjectPtr<class UTexture2D> PaperEN;
	UPROPERTY(EditDefaultsOnly, Category = "本の印刷") TObjectPtr<class UTexture2D> Cloth;
	UPROPERTY(EditDefaultsOnly, Category = "本の印刷") TObjectPtr<class UTexture2D> ClothEN;
};
