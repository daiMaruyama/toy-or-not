// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBHudConfirm.generated.h"

class ATBHUD;
class APlayerController;
class UButton;
class UTBTitleChoice;
class UTextBlock;

/** HUD の確認ダイアログ（部屋を出る、部屋を閉じる、参加者を外す）。見た目と配置は WBP（WBP_HudConfirm）が持つ。
    補足の有無で、2 通りの配置（Short・Tall）を出し分ける。C++ は文字を入れて、ボタンの押下とカーソルを HUD に伝えるだけ。 */
UCLASS()
class TOONSTORY_API UTBHudConfirm : public UUserWidget
{
	GENERATED_BODY()
public:
	// WBP_HudConfirm から作る。WBP が読めないときは、エラーを記録して nullptr を返す。
	static UTBHudConfirm* Create(APlayerController* Owner);
	// 確認を出す。Detail が空なら、補足なしの配置を出す。押下とカーソルは、HUD のヒットボックスと同じ名前で HUD に伝える。
	void Show(ATBHUD* InOwner, const FString& Question, const FString& Detail, FName InCancel, FName InConfirm, const FString& Action);
	void Hide();
	// 見えている配置のボタン。
	UButton* GetCancelButton() const;
	UButton* GetConfirmButton() const;

protected:
	virtual void NativeOnInitialized() override;

private:
	UFUNCTION()
	void CancelClicked();
	UFUNCTION()
	void ConfirmClicked();
	UFUNCTION()
	void CancelHovered();
	UFUNCTION()
	void ConfirmHovered();
	bool IsTall() const;
	bool bLayoutReady = false;
	FName CancelId;
	FName ConfirmId;
	TWeakObjectPtr<ATBHUD> Owner;
	FString ShownQuestion;
	FString ShownDetail;
	FString ShownAction;

	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> ShortLayout;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> TallLayout;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> QuestionShort;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> QuestionTall;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> CancelShort;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> ConfirmShort;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> CancelTall;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> ConfirmTall;
};
