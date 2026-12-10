// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Kismet/KismetMathLibrary.h" // EEasingFunc用
#include "TBCharacterData.generated.h"

USTRUCT(BlueprintType)
struct FTBHumanMovement
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "人間",
	          meta = (DisplayName = "歩く速さ", Units = "cm/s", ClampMin = "0"))
	float WalkSpeed = 255.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "人間",
	          meta = (DisplayName = "地上での加速度", Units = "cm/s^2", ClampMin = "1"))
	float GroundAcceleration = 2700.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "人間",
	          meta = (DisplayName = "地上での制動力", Units = "cm/s^2", ClampMin = "1"))
	float GroundBraking = 2500.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "人間",
	          meta = (DisplayName = "人形を担いでいるときの速さ", Units = "cm/s", ClampMin = "0"))
	float CarrySpeed = 170.f;
	/** 歩く速さに対する割合 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "人間",
	          meta = (DisplayName = "しゃがんでいるときの速さ", ClampMin = "0", ClampMax = "1"))
	float CrouchSpeedRatio = .48f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "人間",
	          meta = (DisplayName = "ジャンプの強さ", Units = "cm/s", ClampMin = "0"))
	float JumpVelocity = 420.f;
	/** 歩いたまま乗り越えられる段差の高さ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "人間",
	          meta = (DisplayName = "乗り越えられる段差", Units = "cm", ClampMin = "0"))
	float MaxStepHeight = 45.f;
};

USTRUCT(BlueprintType)
struct FTBToyMovement
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "人形",
	          meta = (DisplayName = "歩く速さ", Units = "cm/s", ClampMin = "0"))
	float WalkSpeed = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "人形",
	          meta = (DisplayName = "走る速さ", Units = "cm/s", ClampMin = "0"))
	float SprintSpeed = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "人形",
	          meta = (DisplayName = "ジャンプの強さ", Units = "cm/s", ClampMin = "0"))
	float JumpVelocity = 400.f;
	/** 歩いたまま乗り越えられる段差の高さ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "人形",
	          meta = (DisplayName = "乗り越えられる段差", Units = "cm", ClampMin = "0"))
	float MaxStepHeight = 8.f;
};

USTRUCT(BlueprintType)
struct FTBViewFeel
{
	GENERATED_BODY()
	/** 視点の向きに体が追いつく速さ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "共通",
	          meta = (DisplayName = "振り向く速さ", Units = "deg/s", ClampMin = "0"))
	float TurnRate = 540.f;
	/** 段差を上り下りしたとき、目線の高さがこの速さで追いつく。大きいほど速い */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "共通",
	          meta = (DisplayName = "段差で目線が追いつく速さ", ClampMin = "1"))
	float StepSmoothSpeed = 12.f;
	/** 段差で目線を遅らせる最大の高さ。これを超える分は遅らせずに追従する */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "共通",
	          meta = (DisplayName = "段差で目線を遅らせる最大", Units = "cm", ClampMin = "0"))
	float StepSmoothMax = 60.f;
};

USTRUCT(BlueprintType)
struct FTBCarryCameraFeel
{
	GENERATED_BODY()
	/** 担がれている間の見下ろし角。左右には回り込めるが、上下は固定 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "担がれカメラ",
	          meta = (DisplayName = "見下ろす角度", Units = "Degrees", ClampMin = "-89", ClampMax = "0"))
	float ViewPitch = -40.f;
	/** 担ぐ人間からカメラまでの距離 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "担がれカメラ",
	          meta = (DisplayName = "カメラの距離", Units = "cm", ClampMin = "0"))
	float ArmLength = 450.f;
	/** 担ぐ人間の足元からの、注視点の高さ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "担がれカメラ",
	          meta = (DisplayName = "注視点の高さ", Units = "cm"))
	float LookHeight = 80.f;
	/** 一人称から担がれカメラへつなぐ時間 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "担がれカメラ",
	          meta = (DisplayName = "担がれたときの切り替え時間", Units = "s", ClampMin = "0"))
	float BlendTime = .45f;
	/** 下ろされるときは担ぐ人の頭を横切るので短くする */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "担がれカメラ",
	          meta = (DisplayName = "下ろされたときの切り替え時間", Units = "s", ClampMin = "0"))
	float ReleaseBlendTime = .12f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "担がれカメラ", meta = (DisplayName = "切り替えの動き方"))
	TEnumAsByte<EEasingFunc::Type> BlendEase = EEasingFunc::EaseInOut;
	/** 動き方の効きの強さ */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "担がれカメラ",
	          meta = (DisplayName = "切り替えの効きの強さ", ClampMin = "1"))
	float BlendExp = 2.f;
};

USTRUCT(BlueprintType)
struct FTBFirstPersonHandTuning
{
	GENERATED_BODY()

	/** Distance each hand moves out from its authored pose. Does not apply to wheels. */
	UPROPERTY(EditAnywhere, Category = "移動", meta = (DisplayName = "手を外側に寄せる距離", Units = "cm"))
	float HandSpread = 4.7f;
	/** Forward/backward and vertical wrist swing, including wrist pitch. */
	UPROPERTY(EditAnywhere, Category = "移動", meta = (DisplayName = "歩行時の腕振り倍率", ClampMin = "0"))
	float WalkSwing = 1.f;
	UPROPERTY(EditAnywhere, Category = "移動", meta = (DisplayName = "全力走行時の腕振り倍率", ClampMin = "0"))
	float SprintSwing = 2.f;
	/** Amount the visible hand or wheel rises from the lower edge during a stride. */
	UPROPERTY(EditAnywhere, Category = "移動", meta = (DisplayName = "歩行・走行で映り込む高さの倍率", ClampMin = "0"))
	float StepLiftScale = 1.f;
	UPROPERTY(EditAnywhere, Category = "エモート", meta = (DisplayName = "エモートで上下する距離の倍率", ClampMin = "0"))
	float EmoteHeightScale = 1.f;
	/** Right hand relative to the carrier's facing. Yaw and roll mirror on the left. */
	UPROPERTY(EditAnywhere, Category = "両手持ち", meta = (DisplayName = "持つときの右手首の角度"))
	FRotator GripRotation = FRotator(9., -9., 14.);
};

USTRUCT(BlueprintType)
struct FTBFirstPersonHands
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = "手元")
	TSoftObjectPtr<class UStaticMesh> Mesh;
	UPROPERTY(EditAnywhere, Category = "手元")
	FTransform CameraOffset = FTransform::Identity;
	/** Optional independent right-hand mesh. A single-piece vehicle keeps Mesh rigid. */
	UPROPERTY(EditAnywhere, Category = "手元")
	TSoftObjectPtr<class UStaticMesh> RightMesh;
	UPROPERTY(EditAnywhere, Category = "手元", meta = (DisplayName = "この外見の調整値を使う"))
	bool bOverrideHandTuning = false;
	UPROPERTY(EditAnywhere, Category = "手元", meta = (DisplayName = "この外見の調整値", EditCondition = "bOverrideHandTuning", EditConditionHides))
	FTBFirstPersonHandTuning HandTuning;
};

/** 人間・人形の動きの手触り。人間と人形は同じキャラのクラスで、試合ごとに役が切り替わる */
UCLASS(BlueprintType)
class TOONSTORY_API UTBCharacterData : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "人間", meta = (ShowOnlyInnerProperties))
	FTBHumanMovement Human;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "人形", meta = (ShowOnlyInnerProperties))
	FTBToyMovement Toy;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "共通", meta = (ShowOnlyInnerProperties))
	FTBViewFeel View;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "担がれカメラ", meta = (ShowOnlyInnerProperties))
	FTBCarryCameraFeel CarryCamera;
	UPROPERTY(EditAnywhere, Category = "一人称", meta = (DisplayName = "共通の手元調整"))
	FTBFirstPersonHandTuning DefaultHandTuning;
	/** 外見BPごとの手元。キーは人間の外見BPまたはToyCatalogueの表示BP。 */
	UPROPERTY(EditAnywhere, Category = "一人称")
	TMap<TSoftClassPtr<AActor>, FTBFirstPersonHands> FirstPersonHands;
};

namespace TB
{
	// UTBDataSettings で選んだキャラのデータ。未設定なら C++ の初期値。
	TOONSTORY_API const UTBCharacterData& CharacterData();
}
