// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBTitleChoice.generated.h"

class UButton;
class UTextBlock;

/** タイトルの選択肢（部屋をつくる、など）。見た目と配置は WBP（WBP_TitleChoice など）が持つ。
    通常・カーソル・押下・押せない、の 4 つの状態ごとに、WBP が 2 つの層を持つ。
    ・Back: 面。Button の外（下）にある。押せないときも色あせの効果を受けない。
    ・Layer: 文字と矢印。Button の中身。押せないときは Button と一緒に色あせる。
    C++ は Button の状態に合わせて、この 2 つを出し入れするだけ。押されたときは GetButton() の OnClicked に結ぶ。 */
UCLASS()
class TOONSTORY_API UTBTitleChoice : public UUserWidget
{
	GENERATED_BODY()
public:
	enum class EFace : uint8
	{
		Normal,
		Hover,
		Pressed,
		Disabled,
	};
	void SetCaption(const FText& Text);
	UButton* GetButton() const
	{
		return Button;
	}
	// いま出している層。
	EFace GetFace() const
	{
		return Face;
	}
	// 押せるかどうか。Button と層を合わせて切り替える（部品ぜんたいは押せなくしない。見えている状態は GetButton()->GetIsEnabled() で読む）。
	virtual void SetIsEnabled(bool bInIsEnabled) override;

protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual void NativeOnAddedToFocusPath(const FFocusEvent& Event) override;
	virtual void NativeOnRemovedFromFocusPath(const FFocusEvent& Event) override;

private:
	UFUNCTION()
	void ButtonStateChanged();
	void ShowFace();
	bool bFocused = false;
	EFace Face = EFace::Normal;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UButton> Button;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> NormalBack;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> HoverBack;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> PressedBack;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> DisabledBack;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> NormalLayer;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> HoverLayer;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> PressedLayer;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> DisabledLayer;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NormalCaption;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> HoverCaption;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> PressedCaption;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> DisabledCaption;
};
