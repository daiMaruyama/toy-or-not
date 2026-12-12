// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Types/SlateEnums.h"
#include "TBOptionRow.generated.h"

class UProgressBar;
class UComboBoxString;
class UButton;
class USlider;
class UTBChoiceItem;
class UTextBlock;

/** 設定の 1 行（スライダー型か選択肢型）。見た目と配置は WBP_OptionRow 系が持ち、C++ は値と入力だけを扱う。 */
UCLASS()
class TOONSTORY_API UTBOptionRow : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetLabel(const FText& Label);
	void Refresh();
	TFunction<bool()> VisibleFor;
	TFunction<FString()> Value;
	TFunction<TArray<FString>()> Choices;
	TFunction<void(int32 Index)> Select;
	bool IsChoiceOpen() const;
	// 0〜1。スライダーがあるときだけ使う。
	TFunction<float()> Fill;
	// スライダーを動かしている途中（0〜1）。すぐ反映してよいものだけ反映し、保存はしない。
	TFunction<void(float Fraction)> Slide;
	// スライダーから手を離したとき。ここで保存する。
	TFunction<void()> Released;
	// スライダーの目盛りの幅（0〜1 の割合）。0 なら目盛りなし。
	float SliderStep = 0.f;
	// 値を変えたあと。ほかの行の表示も変わることがある。
	TFunction<void()> Changed;

protected:
	virtual void NativeOnInitialized() override;

private:
	UFUNCTION()
	UWidget* ChoiceText(FString Choice);
	UFUNCTION()
	void SelectChoice(FString Choice, ESelectInfo::Type Source);
	UFUNCTION()
	void SliderMoved(float Fraction);
	UFUNCTION() void Decrease();
	UFUNCTION() void Increase();
	UFUNCTION()
	void SliderGrabbed();
	UFUNCTION()
	void SliderReleased();
	void RefreshText();
	bool bDragging = false;
	bool bRefreshing = false;
	// 選択肢の一覧の 1 行に使う WBP（WBP_ChoiceItem）。選択肢型の行の WBP で指定する。
	UPROPERTY(EditDefaultsOnly, Category = "Option Row")
	TSubclassOf<UTBChoiceItem> ChoiceItemClass;
	// 見出し。どの型の行にもある。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> OptionLabel;
	// 選択肢型の行だけにある。
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UComboBoxString> Picker;
	// 以下はスライダー型の行だけにある。
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UButton> MinusButton;
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UButton> PlusButton;
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> TrackFill;
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<USlider> Slider;
	UPROPERTY(Transient, meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ValueText;
};
