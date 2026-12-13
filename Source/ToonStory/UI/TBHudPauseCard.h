// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "UI/TBTitleChoice.h"
#include "TBHudPauseCard.generated.h"

class UTexture2D;

/** ポーズの行動カード。見た目と配置は WBP（WBP_HudPauseCard）が持つ。
    カードごとに違う絵・色・傾きは、WBP_HudPause に置いた各インスタンスの詳細パネルで入れる。
    ここは、入れた値を部品の中の各状態の層へ反映するだけ（NativePreConstruct）。値は C++ に書かない。
    カーソルで浮いて傾きが消える動きは、WBP の「状態ごとの層」が持つ（反映するのは通常・押せないの層の傾きだけ）。 */
UCLASS()
class TOONSTORY_API UTBHudPauseCard : public UTBTitleChoice
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card")
	TObjectPtr<UTexture2D> Icon;
	// 通常・押せないときのカードの面の色。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card")
	FLinearColor FaceColor = FLinearColor::White;
	// 通常・押せないときのカード全体の傾き（度）。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card")
	float Tilt = 0.f;
	// 上のテープの傾き（度）。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card")
	float TapeTilt = 0.f;
	// 右下のキーの札（Esc など）を出すか。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card")
	bool bShowKeyHint = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Card", meta = (EditCondition = "bShowKeyHint"))
	FText KeyHint;
	void UpdateKeyHint(const FString& Override);

protected:
	virtual void NativePreConstruct() override;

private:
	FString ShownKey;
	void Apply();
};
