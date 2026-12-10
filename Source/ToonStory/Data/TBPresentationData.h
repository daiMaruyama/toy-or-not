// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TBPresentationData.generated.h"

USTRUCT(BlueprintType)
struct FTBBookTiming
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "本", meta = (DisplayName = "見開きを見せる時間", Units = "s", ClampMin = "0.65"))
	float OpenSeconds = 1.65f;
	UPROPERTY(EditAnywhere, Category = "本", meta = (DisplayName = "表紙を閉じる時間", Units = "s", ClampMin = "0.01"))
	float TurnSeconds = 1.6f;
	UPROPERTY(EditAnywhere, Category = "本", meta = (DisplayName = "閉じてから引き始めるまで", Units = "s", ClampMin = "0"))
	float ClosedHold = .16f;
	UPROPERTY(EditAnywhere, Category = "本", meta = (DisplayName = "カメラを引く時間", Units = "s", ClampMin = "0.01"))
	float PullSeconds = 3.6f;

	float TurnEnd() const { return OpenSeconds + TurnSeconds; }
	float PullStart() const { return TurnEnd() + ClosedHold; }
	float Duration() const { return PullStart() + PullSeconds; }
};

USTRUCT(BlueprintType)
struct FTBBookRoom
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "本を置く天板（ワールド座標）"))
	FVector Tabletop = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "撮影の基準方向", Units = "Degrees"))
	float Yaw = 0.f;
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "勝者の足元（ワールド座標）"))
	FVector Floor = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "自由時間のカメラ（足元からの相対位置）"))
	FVector FreeEye = FVector(-230, -20, 158);
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "自由時間の注視点（足元からの相対位置）"))
	FVector FreeTarget = FVector(15, -32, 66);

	FTransform TablePose() const { return FTransform(FRotator(0, Yaw, 0), Tabletop); }
	FTransform FloorPose() const { return FTransform(FRotator(0, Yaw, 0), Floor); }
	FVector FreeAim() const { return FloorPose().TransformPosition(FreeTarget); }
	FTransform FreeView() const
	{
		const FVector Eye = FloorPose().TransformPosition(FreeEye);
		return FTransform((FreeAim() - Eye).Rotation(), Eye);
	}
};

USTRUCT(BlueprintType)
struct FTBTidyRoom
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "勝者の立ち位置（ワールド座標）"))
	FTransform FloorMark = FTransform(FVector(46, 290, 23));
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "パンのカメラ位置（立ち位置基準）"))
	FVector PanEye = FVector(280, -402, 237);
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "パンの注視点（立ち位置基準）"))
	FVector PanTarget = FVector(-51, 95, 71);
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "自由時間のカメラ位置（立ち位置基準）"))
	FVector FreeEye = FVector(189, -398, 152);
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "自由時間の注視点（立ち位置基準）"))
	FVector FreeTarget = FVector(-26, -60, 54);
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "自由時間の画角", ClampMin = "5", ClampMax = "170", Units = "Degrees"))
	float FreeFOV = 68.f;
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "カメラの露出を上書き"))
	bool bOverrideExposure = false;
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "露出補正", EditCondition = "bOverrideExposure"))
	float ExposureBias = 14.25f;
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "ブルームの強さ", EditCondition = "bOverrideExposure", ClampMin = "0"))
	float Bloom = .15f;

	FTransform PanOrigin() const { return FTransform((PanTarget - PanEye).Rotation(), PanEye); }
};

USTRUCT(BlueprintType)
struct FTBStageFraming
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "時間切れの本"))
	FTBBookRoom Book;
	UPROPERTY(EditAnywhere, Category = "演出", meta = (DisplayName = "全員収納"))
	FTBTidyRoom Tidy;
};

USTRUCT(BlueprintType)
struct FTBLidFeel
{
	GENERATED_BODY()
	/** 開くときに天井（蓋）を持ち上げる角度 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた",
	          meta = (DisplayName = "開く角度", Units = "Degrees", ClampMin = "0", ClampMax = "80"))
	float OpenAngle = 60.f;
	/** 開いた隙間から差し込む光の、いちばん明るいときの強さ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた", meta = (DisplayName = "光の強さ", ClampMin = "0"))
	float PeakIntensity = 30000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた",
	          meta = (DisplayName = "開くのにかかる時間", Units = "s", ClampMin = "0.01"))
	float OpenSeconds = .25f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた",
	          meta = (DisplayName = "開いたままの時間", Units = "s", ClampMin = "0"))
	float HoldSeconds = .9f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた",
	          meta = (DisplayName = "閉じるのにかかる時間", Units = "s", ClampMin = "0.01"))
	float CloseSeconds = .8f;
	/** 開いた瞬間だけ部屋全体を明るくする量（露出の補正） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた", meta = (DisplayName = "部屋が明るくなる量", ClampMin = "0"))
	float FlashExposure = 2.5f;
	/** 光が引いてから開いた蓋が見えるよう、蓋より早く戻す */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた",
	          meta = (DisplayName = "部屋の明るさが戻るまで", Units = "s", ClampMin = "0.01"))
	float FlashSeconds = .35f;
	// 脱出のゴールの瞬間は、頭でふたを押し上げて、救助・収納より大きく・長く・勢いよく開く。閉じる時間と光が戻る時間は共通。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた",
	          meta = (DisplayName = "脱出で開く角度", Units = "Degrees", ClampMin = "0", ClampMax = "80"))
	float EscapeOpenAngle = 75.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた", meta = (DisplayName = "脱出の光の強さ", ClampMin = "0"))
	float EscapePeakIntensity = 80000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた",
	          meta = (DisplayName = "脱出で開くのにかかる時間", Units = "s", ClampMin = "0.01"))
	float EscapeOpenSeconds = .12f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた",
	          meta = (DisplayName = "脱出で開いたままの時間", Units = "s", ClampMin = "0"))
	float EscapeHoldSeconds = 1.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた", meta = (DisplayName = "脱出で部屋が明るくなる量", ClampMin = "0"))
	float EscapeFlashExposure = 4.f;
	/** ゴールしてから本人を出口へ移すまで。この間にふたが開いて、頭で押し上げたように見せる */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた",
	          meta = (DisplayName = "脱出で出口へ移すまで", Units = "s", ClampMin = "0", ClampMax = "1.5"))
	float EscapeReleaseDelay = .25f;
};

/** 決着からリザルトの画面までの演出。秒は決着の瞬間から数える */
USTRUCT(BlueprintType)
struct FTBResultFeel
{
	GENERATED_BODY()
	/** 決着の瞬間を、そのままの画で見せる時間 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "リザルト",
	          meta = (DisplayName = "決着を見せる時間", Units = "s", ClampMin = "0"))
	float DecisiveSeconds = .8f;
	/** 車・ふたで画面が覆われきる時刻。ここで配置とカメラを切り替える */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "リザルト",
	          meta = (DisplayName = "覆いきる時刻", Units = "s", ClampMin = "0.1"))
	float CoverSeconds = 3.2f;
	/** 覆いが抜けて結果の画面が見えるまで */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "リザルト",
	          meta = (DisplayName = "覆いが抜けるまで", Units = "s", ClampMin = "0.05"))
	float RevealSeconds = .55f;
	/** 車とふたで、覆いきる直前に暗くしはじめる時間（カメラの前を横切る車の隙間を隠す） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "リザルト",
	          meta = (DisplayName = "暗くしはじめる時間", Units = "s", ClampMin = "0"))
	float DarkenSeconds = .15f;
	/** ふたが閉まりきるまで（覆いきる時刻で閉まりきる） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "リザルト",
	          meta = (DisplayName = "ふたが閉まる時間", Units = "s", ClampMin = "0.05"))
	float LidSlamSeconds = .35f;
	// Retain the former timing property for existing assets and Blueprint references.
	UPROPERTY(BlueprintReadOnly, Category = "リザルト", meta = (DeprecatedProperty, DeprecationMessage = "Result speech bubbles have been retired."))
	float MomLineSeconds = 2.5f;
};

USTRUCT(BlueprintType)
struct FTBTelevisionFeel
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "テレビ", meta = (DisplayName = "映像の解像度"))
	FIntPoint CaptureResolution = FIntPoint(512, 288);
	/** 1秒に何回、映像を撮り直すか */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "テレビ",
	          meta = (DisplayName = "映像の更新回数（毎秒）", ClampMin = "1", ClampMax = "30"))
	float CaptureRate = 15.f;
	/** チャンネルを変えたときに砂嵐を挟む時間 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "テレビ",
	          meta = (DisplayName = "切り替えの砂嵐", Units = "s", ClampMin = "0", ClampMax = "2"))
	float NoiseSeconds = .12f;
};

USTRUCT(BlueprintType)
struct FTBRemoteFeel
{
	GENERATED_BODY()
	/** 立ち位置の揺れや乗り直しで、同じ操作が続けて起きないようにする */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "リモコン",
	          meta = (DisplayName = "ボタンを続けて押せるまで", Units = "s", ClampMin = "0"))
	float PressCooldown = .22f;
};

USTRUCT(BlueprintType)
struct FTBPickupFeel
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "電池",
	          meta = (DisplayName = "光る視野の半角", Units = "Degrees", ClampMin = "1", ClampMax = "80"))
	float HighlightHalfAngle = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "電池",
	          meta = (DisplayName = "光る距離", Units = "cm", ClampMin = "1"))
	float HighlightDistance = 600.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "電池",
	          meta = (DisplayName = "縁取りの強さ", ClampMin = "0", ClampMax = "1"))
	float HighlightStrength = .28f;
};

/** 箱のふた・部屋の光、テレビ、リモコン、収集物の演出 */
UCLASS(BlueprintType)
class TOONSTORY_API UTBPresentationData : public UDataAsset
{
	GENERATED_BODY()
public:
	/** ステージごとの撮影位置の初期値。マップ上に目印がある項目は、その位置を優先する。 */
	UPROPERTY(EditAnywhere, Category = "リザルト", meta = (DisplayName = "ステージ別の撮影位置"))
	TMap<int32, FTBStageFraming> StageFraming;
	UPROPERTY(EditAnywhere, Category = "リザルト", meta = (DisplayName = "時間切れの本"))
	TSubclassOf<class ATBBookCamera> BookCameraClass;
	UPROPERTY(EditAnywhere, Category = "リザルト", meta = (DisplayName = "本の進行時間"))
	FTBBookTiming BookTiming;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "箱のふた", meta = (ShowOnlyInnerProperties))
	FTBLidFeel Lid;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "テレビ", meta = (ShowOnlyInnerProperties))
	FTBTelevisionFeel Television;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "リモコン", meta = (ShowOnlyInnerProperties))
	FTBRemoteFeel Remote;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "リザルト", meta = (ShowOnlyInnerProperties))
	FTBResultFeel Result;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "電池", meta = (ShowOnlyInnerProperties))
	FTBPickupFeel Pickup;

#if WITH_EDITOR
	// 1つずつの範囲は ClampMin で守り、ここでは値どうしの関係だけを確かめる。
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};

namespace TB
{
	// UTBDataSettings で選んだ演出のデータ。未設定なら C++ の初期値。
	TOONSTORY_API const UTBPresentationData& PresentationData();
}
