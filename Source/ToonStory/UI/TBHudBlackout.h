// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBHudBlackout.generated.h"

class APlayerController;
class UTextBlock;

/** 全画面の黒（準備中の黒と待ちの文字、入場の残り秒、点火のときの黒帯と暗転）。見た目と配置は WBP（WBP_HudBlackout）が持つ。
    C++ は文字と暗転の濃さを入れて、出す部品を選ぶだけ。 */
UCLASS()
class TOONSTORY_API UTBHudBlackout : public UUserWidget
{
	GENERATED_BODY()
public:
	// WBP_HudBlackout から作る。WBP が読めないときは、エラーを記録して nullptr を返す。
	static UTBHudBlackout* Create(APlayerController* Owner);
	// 準備中。入場の道を見せている間は黒くせず、下に残り秒の帯だけ出す。
	void ShowPreparation(bool bEntrance, const FString& Text);
	// 点火の演出。上下の黒帯と、Fade の濃さの暗転。
	void ShowIgnition(float Fade);
	void Hide();

protected:
	virtual void NativeOnInitialized() override;

private:
	bool bLayoutReady = false;
	// 毎フレーム呼ばれるので、変わったときだけ入れ直す。
	FString ShownWait;
	FString ShownEntrance;
	float ShownFade = -1;
	void SetFade(float Fade);

	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> FullBlack;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> Letterbox;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> WaitText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> EntrancePanel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> EntranceText;
};
