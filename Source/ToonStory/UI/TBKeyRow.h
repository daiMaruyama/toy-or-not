// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBKeyRow.generated.h"

class UButton;
class UTextBlock;

/** キー割り当ての 1 行。見た目と配置は WBP_KeyRow が持つ。キーの欄を押すと割り当て直しに入る。 */
UCLASS()
class TOONSTORY_API UTBKeyRow : public UUserWidget
{
	GENERATED_BODY()
public:
	void Setup(const FText& Label, FName InMappingName);
	// 割り当ては変わるので、毎回キー名を引き直す。
	void Refresh(bool bGamepad = false);
	FName GetMappingName() const
	{
		return MappingName;
	}
	FString GetKeyText() const;
	// 取り消し・確定のあと、押した行の「変える」にフォーカスを戻す。
	void FocusButton();
	// 「変える」を押したとき。
	TFunction<void()> Pressed;
	// 「戻す」を押したとき。
	TFunction<void()> Reset;

protected:
	virtual void NativeOnInitialized() override;

private:
	UFUNCTION()
	void Clicked();
	UFUNCTION()
	void ResetClicked();
	FName MappingName;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> KeyLabel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> KeyText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> ResetLabel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UButton> ChangeButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UButton> ResetButton;
};
