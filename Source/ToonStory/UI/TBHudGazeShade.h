// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBHudGazeShade.generated.h"

class APlayerController;
class UImage;

/** 凝視の縁の影（見られているおもちゃの脈打つ影、凝視している人間のズームに連動する影）。
    濃さの形（外ほど濃い）は WBP（WBP_HudGazeShade）の 4 辺の画像が持つ。C++ は、ルールデータの色と、毎フレーム変わる幅と濃さを入れるだけ。 */
UCLASS()
class TOONSTORY_API UTBHudGazeShade : public UUserWidget
{
	GENERATED_BODY()
public:
	// WBP_HudGazeShade から作る。WBP が読めないときは、エラーを記録して nullptr を返す。
	static UTBHudGazeShade* Create(APlayerController* Owner);
	// Thickness は縁からの幅（ウィジェットの単位）、Alpha はいちばん外側の濃さ。
	void Show(FLinearColor Color, float Thickness, float Alpha);
	void Hide();

protected:
	virtual void NativeOnInitialized() override;

private:
	bool bLayoutReady = false;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UImage> TopEdge;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UImage> BottomEdge;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UImage> LeftEdge;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UImage> RightEdge;
};
