// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBPaperButtonWidget.generated.h"

class UButton;
class UTextBlock;

/** 紙もの調のボタン。見た目と配置は WBP（WBP_PaperButton など）が持ち、C++ は文字と選ばれた状態の出し入れだけを扱う。
    押されたときは GetButton() の OnClicked に結ぶ。 */
UCLASS()
class TOONSTORY_API UTBPaperButton : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetCaption(const FText& Text);
	FText GetCaption() const;
	UButton* GetButton() const
	{
		return Button;
	}
	// 「選ばれている」見た目の層を出し入れする。層の見た目は WBP が決める。
	// ボタンが押せない間は、SelectedLayer のかわりに SelectedDisabledLayer（あれば）を出す。
	// ボタンの押せる・押せないを変えたあとに呼ぶ。
	void SetSelected(bool bSelected);
	bool IsSelected() const
	{
		return bSelectedState;
	}

private:
	bool bSelectedState = false;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UButton> Button;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> Caption;
	// 選ばれているときだけ見える層。無いボタンもある。
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UWidget> SelectedLayer;
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SelectedCaption;
	// 選ばれていて、押せないときの層。
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UWidget> SelectedDisabledLayer;
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SelectedDisabledCaption;
};
