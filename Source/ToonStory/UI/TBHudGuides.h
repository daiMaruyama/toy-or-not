// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/TBHudGuideCue.h"
#include "TBHudGuides.generated.h"

class APlayerController;

/** 3D の目的地に付く案内札（ママの場所・箱・出口）。札は目的地ごとに色違いの部品（WBP_HudGuideCue*）を WBP_HudGuides に置いてある。
    C++ は HUD が決めた置き方を渡し、出さない札を隠すだけ。 */
UCLASS()
class TOONSTORY_API UTBHudGuides : public UUserWidget
{
	GENERATED_BODY()
public:
	// WBP_HudGuides から作る。WBP が読めないときは、エラーを記録して nullptr を返す。
	static UTBHudGuides* Create(APlayerController* Owner);
	// nullptr の札は出さない。
	void Show(const FTBHudGuideLayout* Mom, const FTBHudGuideLayout* Box, const FTBHudGuideLayout* Exit, float U, float S, float ToLocal);
	void Hide();

protected:
	virtual void NativeOnInitialized() override;

private:
	bool bLayoutReady = false;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBHudGuideCue> MomCue;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBHudGuideCue> BoxCue;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBHudGuideCue> ExitCue;
};
