// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBHelpBadge.generated.h"

class UTextBlock;

/** 遊び方の漫画の各コマにつく、番号と見出しの札。見た目と配置は WBP（WBP_HelpBadge）が持ち、C++ は文字を入れるだけ。 */
UCLASS()
class TOONSTORY_API UTBHelpBadge : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetNumber(int32 Number);
	void SetCaption(const FText& Text);

private:
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NumberText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> CaptionText;
};
