// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBChoiceItem.generated.h"

class UTextBlock;

/** 選択肢の一覧の 1 行。見た目は WBP_ChoiceItem が持ち、C++ は文字を入れるだけ。 */
UCLASS()
class TOONSTORY_API UTBChoiceItem : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetLabel(const FString& Label);

private:
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> ChoiceLabel;
};
