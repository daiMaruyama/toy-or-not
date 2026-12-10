// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBChatLine.generated.h"

class URichTextBlock;
class UTextBlock;

/** チャットの 1 行。見た目と配置は WBP（WBP_ChatLine、お知らせは WBP_ChatNotice）が持ち、C++ は文字を入れるだけ。 */
UCLASS()
class TOONSTORY_API UTBChatLine : public UUserWidget
{
	GENERATED_BODY()
public:
	// 発言の行は「名前：本文」を1つの RichText に、お知らせの行は本文だけを入れる。
	void SetLine(const FString& Name, const FString& Message);
	// 発言の行に入れる書式つきの文。名前は Name のスタイルで囲み、記号は書式として読まれないよう置き換える。
	static FString LineMarkup(const FString& Name, const FString& Message);

private:
	// 発言の行。色と字はテキストスタイルの表（WBP で指定）が持つ。
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<URichTextBlock> LineText;
	// お知らせの行。
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MessageText;
};
