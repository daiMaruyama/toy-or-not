// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBHudGuideCue.generated.h"

class UScaleBox;
class USizeBox;
class UTextBlock;

// 3D の目的地に付く案内札の置き方。位置と大きさは HUD の Canvas と同じピクセルで持つ。
struct FTBHudGuideLayout
{
	// 札の左上と大きさ。
	FVector2D Panel = FVector2D::ZeroVector;
	FVector2D Size = FVector2D::ZeroVector;
	// 目的地が見えている（または画面の上下の端の先にある）とき、ピンと線で目的地とつなぐ。
	bool bAnchored = false;
	FVector2D Pin = FVector2D::ZeroVector;
	FVector2D Join = FVector2D::ZeroVector;
	// 画面の上下の端の先にあるときは、ピンの代わりに上下の矢印。-1 で上向き、1 で下向き。
	bool bVerticalEdge = false;
	float EdgeSign = 1;
	// 横を向けば見えるときは、札の中に左右の矢印。
	bool bArrowLeft = false;
	bool bArrowRight = false;
	FString Label;
	FString Detail;
};

/** 3D の目的地に付く案内札 1 つ（札、ピン、つなぐ線、矢印）。見た目は WBP（WBP_HudGuideCue と色違い）が持つ。
    目的地の位置は毎フレーム変わるので、C++ は HUD が決めた位置と大きさを部品に入れ、出す部品を選ぶだけ。 */
UCLASS()
class TOONSTORY_API UTBHudGuideCue : public UUserWidget
{
	GENERATED_BODY()
public:
	// U は札の文字の大きさ、S はピンや矢印の大きさ（どちらも HUD の Canvas と同じ倍率）。ToLocal はピクセルからウィジェットの単位への倍率。
	void Show(const FTBHudGuideLayout& Layout, float U, float S, float ToLocal);
	void Hide();

protected:
	virtual void NativeOnInitialized() override;

private:
	bool bLayoutReady = false;
	FString ShownLabel;
	FString ShownDetail;

	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> Connector;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> EdgeArrow;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> PinOuter;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> PinInner;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<USizeBox> Panel;
	// 札は U が 1 のときの大きさで作ってあり、ここで倍率をかける（文字を縮めた絵にせず、その大きさで描かせる）。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UScaleBox> PanelScale;
	// 目的地とつながっている札は中央ほど濃い影、画面の横の端の札は一様な影。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> CenterShade;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> EdgeShade;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> LeftArrow;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> RightArrow;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> LeftGap;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> RightGap;
	// 補足がないときは、文字を少し下げる。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> LabelDrop;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> LabelText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> DetailText;
};
