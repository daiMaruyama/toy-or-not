// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBOptionLabel.generated.h"

class UTextBlock;

/** 設定のページに並べる見出しや注記。見た目と余白は WBP（WBP_OptionHeading、WBP_OptionNote）が持ち、C++ は文字を入れるだけ。 */
UCLASS()
class TOONSTORY_API UTBOptionLabel : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetText(const FText& Text);

private:
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> LabelText;
};
