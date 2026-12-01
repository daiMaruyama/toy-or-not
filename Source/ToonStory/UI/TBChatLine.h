// Copyright (c) 2026 Mamodou. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBChatLine.generated.h"

class UTextBlock;

/** チャットの 1 行。見た目と配置は WBP（WBP_ChatLine、お知らせは WBP_ChatNotice）が持ち、C++ は文字を入れるだけ。 */
UCLASS()
class TOONSTORY_API UTBChatLine : public UUserWidget
{
	GENERATED_BODY()
public:
	// 名前の欄は、発言の行にだけある（お知らせの行には無い）。
	void SetLine(const FString& Name, const FString& Message);

private:
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> MessageText;
};
