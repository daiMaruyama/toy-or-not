// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBHudPause.generated.h"

class ATBHUD;
class APlayerController;
class UTBTitleChoice;
class UTextBlock;

/** HUD のポーズ。見た目と配置は WBP（WBP_HudPause）が持つ。
    3 枚の行動カードと、足元の 2 つのボタンは、状態ごとの層（通常・カーソル）を WBP が持つ。
    C++ は文字を入れて、押下とカーソルを HUD のヒットボックスと同じ名前で HUD に伝えるだけ。座標や角度は入れない。 */
UCLASS()
class TOONSTORY_API UTBHudPause : public UUserWidget
{
	GENERATED_BODY()
public:
	// WBP_HudPause から作る。WBP が読めないときは、エラーを記録して nullptr を返す。
	static UTBHudPause* Create(APlayerController* Owner);
	void Show(ATBHUD* InOwner);
	void Hide();
	// テスト用。
	UTBTitleChoice* GetResetCard() const
	{
		return ResetCard;
	}
	UTBTitleChoice* GetResumeCard() const
	{
		return ResumeCard;
	}
	UTBTitleChoice* GetPlayersCard() const
	{
		return PlayersCard;
	}
	UTBTitleChoice* GetOptionsButton() const
	{
		return OptionsButton;
	}
	UTBTitleChoice* GetLeaveButton() const
	{
		return LeaveButton;
	}

protected:
	virtual void NativeOnInitialized() override;

private:
	void Press(FName Id);
	void Hover(FName Id);
	UFUNCTION()
	void ResetClicked();
	UFUNCTION()
	void ResumeClicked();
	UFUNCTION()
	void PlayersClicked();
	UFUNCTION()
	void OptionsClicked();
	UFUNCTION()
	void LeaveClicked();
	UFUNCTION()
	void ResetHovered();
	UFUNCTION()
	void ResumeHovered();
	UFUNCTION()
	void PlayersHovered();
	UFUNCTION()
	void OptionsHovered();
	UFUNCTION()
	void LeaveHovered();
	bool bLayoutReady = false;
	TWeakObjectPtr<ATBHUD> Owner;

	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> TitleText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NoteText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> ResetCard;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> ResumeCard;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> PlayersCard;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> OptionsButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> LeaveButton;
};
