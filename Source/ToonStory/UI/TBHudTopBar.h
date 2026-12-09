// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBHudTopBar.generated.h"

class APlayerController;
class UTextBlock;

/** 試合中の上の 3 つ（目標の札・時計・集計）。見た目と配置は WBP（WBP_HudTopBar）が持つ。
    陣営の名前、残り 10 秒の時計、箱の絵は、色や絵の違う部品を WBP に置いて出し分ける。C++ は文字と数を入れるだけ。 */
UCLASS()
class TOONSTORY_API UTBHudTopBar : public UUserWidget
{
	GENERATED_BODY()
public:
	// WBP_HudTopBar から作る。WBP が読めないときは、エラーを記録して nullptr を返す。
	static UTBHudTopBar* Create(APlayerController* Owner);
	// Objective は目標の文字のキー。
	void Show(bool bHuman, const TCHAR* Objective, int32 Seconds, int32 Collected, int32 Required, int32 Boxed, int32 ToyTotal);
	void Hide();

protected:
	virtual void NativeOnInitialized() override;

private:
	bool bLayoutReady = false;
	// 毎フレーム呼ばれるので、変わったときだけ文字を入れ直す。
	FString ShownObjective;
	int32 ShownSeconds = INDEX_NONE;
	int32 ShownCollected = INDEX_NONE;
	int32 ShownRequired = INDEX_NONE;
	int32 ShownBoxed = INDEX_NONE;
	int32 ShownToyTotal = INDEX_NONE;

	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> ToyTeamText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> HumanTeamText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> GoalText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> ClockText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> UrgentClockText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> CollectedText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> RequiredText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> BoxedText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> ToyTotalText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> BoxEmptyIcon;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> BoxFullIcon;
};
