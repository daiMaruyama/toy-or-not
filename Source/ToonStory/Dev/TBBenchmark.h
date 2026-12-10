// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "TBBenchmark.generated.h"

class APlayerController;

/** 計測の視点。ロビーのカメラなど、ほかが視点を決めても、最後にこの位置・向き・視野角で上書きする。 */
UCLASS(Transient)
class TOONSTORY_API UTBBenchCameraModifier : public UCameraModifier
{
	GENERATED_BODY()
public:
	UTBBenchCameraModifier();
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
	APlayerCameraManager* GetOwner() const { return CameraOwner; }
	void SetView(const FVector& InLocation, const FRotator& InRotation, float InFOV)
	{
		Location = InLocation;
		Rotation = InRotation;
		FOV = InFOV;
	}

private:
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	float FOV = 90.f;
};

/**
 * 重さの計測（コンソールの TBBench）。今のマップの PlayerStart を視点にして、人間とおもちゃの目の高さで4方向ずつ同じ秒数映し、
 * フレーム・ゲーム・描画・RHI・GPU の時間を Saved/Benchmark に書き出す。Shipping 以外の配布版でも使える。
 * 毎回同じ場所・向き・秒数で測るので、直す前と後を比べられる。
 */
UCLASS()
class TOONSTORY_API UTBBenchmark : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual ETickableTickType GetTickableTickType() const override;
	virtual bool IsTickable() const override { return Step != EStep::Idle; }

	/** 計測を始める。SecondsPerView は1方向を記録する秒数。bQuit なら書き出したあとゲームを閉じる。 */
	void Start(UWorld* World, float SecondsPerView, bool bQuit);

private:
	enum class EStep : uint8 { Idle, WaitCurtain, Settle, Warmup, Record };

	// 1フレーム分（ミリ秒）。stat unit と同じ値を読む。
	struct FSample
	{
		float Frame = 0, Game = 0, Render = 0, RHI = 0, GPU = 0;
	};
	struct FView
	{
		FVector Location = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		int32 Spot = 0;
		int32 Direction = 0;
		// おもちゃの目の高さ。false は人間。
		bool bToy = false;
		TArray<FSample> Samples;
	};
	// 測る前の設定と、計測のために変えたもの。終わったら、変えたものだけ戻す。
	struct FSavedCVar
	{
		FString Value;
		// 書き換えた人の優先度（ECVF_SetBy...）。同じ優先度で戻し、オプション画面などが後から書けるようにする。
		uint32 SetBy = 0;
	};
	struct FSavedSettings
	{
		FSavedCVar MaxFPS;
		FSavedCVar VSync;
		FSavedCVar SecondaryScreenPercentage;
		bool bSmoothFrameRate = false;
		FIntPoint Resolution = FIntPoint::ZeroValue;
		int32 WindowMode = 0;
		bool bShowHUD = true;
		bool bSaved = false;
	};

	bool IsReady(const UWorld& World, double Now);
	void Prepare(UWorld& World);
	void BuildViews(UWorld& World);
	// 視点にする場所の足もと（床の高さ、向き）。PlayerStart が無ければプレイヤーの足もと。
	static TArray<FTransform> PickSpots(UWorld& World);
	void BeginView(int32 Index);
	void TakeShot();
	void Finish();
	void Abort(const TCHAR* Reason);
	// 設定・隠した体と UI・操作を戻し、視点の上書きをやめて待機に戻る。
	void Restore();
	void SaveSettings(const APlayerController* PC);
	void RestoreSettings();
	void RestorePlayer();
	void HideWidgets();
	void RestoreWidgets();
	// 体（自分の画面だけ）と UI を隠し、視点を今の FView に合わせる。プレイヤーの出し直しやカメラの作り直しにも追いつく。
	void HoldView();
	static FSample ReadSample();
	FString Describe(const UWorld& World) const;
	static FString DescribeMemory();
	// 「Prefix,件数,フレームの中央値,p95,ゲーム,描画,RHI,GPU,一番遅い担当,ヒッチ数」の1行。
	static FString Summarize(const TArray<FSample>& Samples, const FString& Prefix);

	EStep Step = EStep::Idle;
	double StepStarted = 0;
	// 幕が開いて、プレイヤーがそろった最初の時刻。0はまだ。
	double ReadySince = 0;
	float SecondsPerView = 3.f;
	bool bQuit = false;
	int32 Current = 0;
	TArray<FView> Views;
	TWeakObjectPtr<UWorld> TargetWorld;
	TWeakObjectPtr<UTBBenchCameraModifier> Modifier;
	FString OutputStem;
	FSavedSettings Saved;
	// 操作を止めた相手。マップが切り替わっても同じ PlayerController が残るので、それを戻す。
	TWeakObjectPtr<APlayerController> LockedPlayer;
	// 自分の画面にだけ映さないようにした体と、その見た目の子アクター（PlayerController の HiddenActors に足したもの）。
	TArray<TWeakObjectPtr<AActor>> HiddenBodies;
	// 見えなくした UI と、その前の見え方（ESlateVisibility）。外さずに隠すので、終わったら元に戻せる。
	struct FHiddenWidget
	{
		TWeakObjectPtr<class UUserWidget> Widget;
		uint8 Visibility = 0;
	};
	TArray<FHiddenWidget> HiddenWidgets;
	bool bRegionOpen = false;
	bool bShotTaken = false;
};
