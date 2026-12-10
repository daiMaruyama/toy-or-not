// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Dev/TBBenchmark.h"
#include "ToonStory.h"
#include "Character/TBCharacterGeometry.h"
#include "Data/TBRuleData.h"
#include "UI/Loading/TBLoadingScreenSubsystem.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "RenderTimer.h"
#include "Scalability.h"
#include "UnrealClient.h"
#include "UnrealEngine.h"

namespace
{
	// 幕が開いてプレイヤーがそろってから、この秒数そのままなら準備ができたとみなす。
	constexpr double ReadySeconds = 2.;
	// 準備のあと、テクスチャの読み込みなどが落ち着くまで待つ秒数。
	constexpr double SettleSeconds = 3.;
	// 視点を移したあと、記録を始めるまでの秒数。移った直後の読み込みを数に入れない。
	constexpr double WarmupSeconds = 1.5;
	// 視点を移してからスクショを撮るまでの秒数。暖機より短くして、記録には入れない。
	constexpr double ShotDelaySeconds = .5;
	// この秒数を過ぎてもそろわなければ、あきらめて測り始める。
	constexpr double ReadyLimitSeconds = 60.;
	constexpr int32 MaxSpots = 6;
	constexpr int32 Directions = 4;
	// 床から目までの高さ。ゲームのカプセルとカメラの位置に合わせる。
	constexpr double HumanEye = TBCharacterGeometry::HumanHalfHeight + TBCharacterGeometry::HumanEyeHeight;
	constexpr double ToyEye = TBCharacterGeometry::ToyHalfHeight + TBCharacterGeometry::ToyEyeHeight;
	// PlayerStart の下にこの距離まで床を探す。
	constexpr double FloorSearch = 300.;
	constexpr double ViewPitch = -5.;
	constexpr float HitchMilliseconds = 50.f;
	// 測る解像度。どのPCでも同じ大きさの絵で比べる。
	const FIntPoint Resolution(1920, 1080);

	IConsoleVariable* FindCVar(const TCHAR* Name)
	{
		return IConsoleManager::Get().FindConsoleVariable(Name);
	}

	const TCHAR* EyeName(bool bToy)
	{
		return bToy ? TEXT("Toy") : TEXT("Human");
	}

	// Insights で視点ごとに切り出す区間の名前（例 TBBench S2D0Human）。
	FString RegionName(int32 Spot, int32 Direction, bool bToy)
	{
		return FString::Printf(TEXT("TBBench S%dD%d%s"), Spot, Direction, EyeName(bToy));
	}

	FString MapNameOf(const UWorld& World)
	{
		return UWorld::RemovePIEPrefix(World.GetMapName());
	}
}

UTBBenchCameraModifier::UTBBenchCameraModifier()
{
	// 数が大きいほど後に効く。ほかのモディファイアより後に上書きする。
	Priority = 255;
}

bool UTBBenchCameraModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	InOutPOV.Location = Location;
	InOutPOV.Rotation = Rotation;
	InOutPOV.FOV = FOV;
	return false;
}

bool UTBBenchmark::ShouldCreateSubsystem(UObject* Outer) const
{
	return !UE_BUILD_SHIPPING && !IsRunningDedicatedServer();
}

void UTBBenchmark::Deinitialize()
{
	if (Step != EStep::Idle) Restore();
	Super::Deinitialize();
}

TStatId UTBBenchmark::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTBBenchmark, STATGROUP_Tickables);
}

ETickableTickType UTBBenchmark::GetTickableTickType() const
{
	return HasAnyFlags(RF_ClassDefaultObject) ? ETickableTickType::Never : ETickableTickType::Conditional;
}

void UTBBenchmark::Start(UWorld* World, float InSecondsPerView, bool bInQuit)
{
	if (Step != EStep::Idle)
	{
		UE_LOG(LogToonStory, Warning, TEXT("TBBench: もう測っている最中"));
		return;
	}
	if (!World)
	{
		UE_LOG(LogToonStory, Warning, TEXT("TBBench: ゲームの中で実行してください"));
		return;
	}
	TargetWorld = World;
	SecondsPerView = FMath::Max(.5f, InSecondsPerView);
	bQuit = bInQuit;
	Views.Reset();
	Current = 0;
	ReadySince = 0;
	Step = EStep::WaitCurtain;
	StepStarted = FPlatformTime::Seconds();
	UE_LOG(LogToonStory, Display, TEXT("TBBench: 幕が開いてプレイヤーがそろうのを待つ"));
}

void UTBBenchmark::Tick(float DeltaTime)
{
	UWorld* World = TargetWorld.Get();
	if (!World)
	{
		Abort(TEXT("マップが変わった"));
		return;
	}
	const double Now = FPlatformTime::Seconds();
	const double Elapsed = Now - StepStarted;
	switch (Step)
	{
	case EStep::WaitCurtain:
		if (!IsReady(*World, Now) && Elapsed < ReadyLimitSeconds) return;
		Prepare(*World);
		if (Views.IsEmpty())
		{
			Abort(TEXT("視点にできる場所がない"));
			return;
		}
		Step = EStep::Settle;
		StepStarted = Now;
		return;
	case EStep::Settle:
		HoldView();
		if (Elapsed >= SettleSeconds) BeginView(0);
		return;
	case EStep::Warmup:
		HoldView();
		if (Elapsed >= ShotDelaySeconds) TakeShot();
		if (Elapsed < WarmupSeconds) return;
		TRACE_BEGIN_REGION(*RegionName(Views[Current].Spot, Views[Current].Direction, Views[Current].bToy));
		bRegionOpen = true;
		Step = EStep::Record;
		StepStarted = Now;
		return;
	case EStep::Record:
		HoldView();
		Views[Current].Samples.Add(ReadSample());
		if (Elapsed < SecondsPerView) return;
		TRACE_END_REGION(*RegionName(Views[Current].Spot, Views[Current].Direction, Views[Current].bToy));
		bRegionOpen = false;
		if (Current + 1 < Views.Num()) BeginView(Current + 1);
		else Finish();
		return;
	default:
		return;
	}
}

bool UTBBenchmark::IsReady(const UWorld& World, double Now)
{
	// 起動直後は幕もプレイヤーもまだ無い。幕が開き、体を持ったプレイヤーがいる状態が続いたら始める。
	const APlayerController* PC = World.GetFirstPlayerController();
	const bool bReady = World.HasBegunPlay() && PC && PC->GetPawn() && PC->PlayerCameraManager &&
	                    !UTBLoadingScreenSubsystem::IsCovering(GetGameInstance());
	if (!bReady)
	{
		ReadySince = 0;
		return false;
	}
	if (ReadySince <= 0) ReadySince = Now;
	return Now - ReadySince >= ReadySeconds;
}

void UTBBenchmark::Prepare(UWorld& World)
{
	// 上限や VSync で待たされると、本当の重さが見えない。
	// 今の優先度のまま書き換える（強い優先度で書くと、後からオプション画面が書けなくなる）。
	APlayerController* PC = World.GetFirstPlayerController();
	SaveSettings(PC);
	if (IConsoleVariable* MaxFPS = FindCVar(TEXT("t.MaxFPS"))) MaxFPS->Set(TEXT("0"), EConsoleVariableFlags(Saved.MaxFPS.SetBy));
	if (IConsoleVariable* VSync = FindCVar(TEXT("r.VSync"))) VSync->Set(TEXT("0"), EConsoleVariableFlags(Saved.VSync.SetBy));
	// MacのRetinaでは3Dを半分で描く設定がある。Retinaなしで測った基準値と同じ画素数で描く。
	if (IConsoleVariable* Secondary = FindCVar(TEXT("r.SecondaryScreenPercentage.GameViewport")))
		Secondary->Set(TEXT("100"), EConsoleVariableFlags(Saved.SecondaryScreenPercentage.SetBy));
	GEngine->bSmoothFrameRate = false;
	FSystemResolution::RequestResolutionChange(Resolution.X, Resolution.Y, EWindowMode::Windowed);
	if (PC)
	{
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		LockedPlayer = PC;
	}
	BuildViews(World);
	HoldView();
	OutputStem = FPaths::ProjectSavedDir() / TEXT("Benchmark") /
	             FString::Printf(TEXT("%s_%s"), *MapNameOf(World), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")));
	UE_LOG(LogToonStory, Display, TEXT("TBBench: %dか所×%d方向×2つの目の高さを、各%.1f秒測る"), Views.Num() / (Directions * 2), Directions,
	       SecondsPerView);
}

void UTBBenchmark::BuildViews(UWorld& World)
{
	const TArray<FTransform> Spots = PickSpots(World);
	// 1か所ごとに、人間の目の高さで4方向、おもちゃの目の高さで4方向。
	for (int32 Spot = 0; Spot < Spots.Num(); ++Spot)
	{
		for (const bool bToy : {false, true})
		{
			for (int32 Direction = 0; Direction < Directions; ++Direction)
			{
				FView& View = Views.AddDefaulted_GetRef();
				View.Location = Spots[Spot].GetLocation() + FVector(0., 0., bToy ? ToyEye : HumanEye);
				View.Rotation = FRotator(ViewPitch, Spots[Spot].Rotator().Yaw + 360. / Directions * Direction, 0.);
				View.Spot = Spot + 1;
				View.Direction = Direction;
				View.bToy = bToy;
			}
		}
	}
}

TArray<FTransform> UTBBenchmark::PickSpots(UWorld& World)
{
	// 真下の床を探す。見えない当たり判定の箱に乗らないよう、目に見える物だけに当てる。
	// 見つからなければ、カプセルの半分の高さだけ下を床とする。
	TArray<AActor*> Pawns;
	for (TActorIterator<APawn> It(&World); It; ++It) Pawns.Add(*It);
	const auto Feet = [&World, &Pawns](const AActor& Actor)
	{
		const FVector Center = Actor.GetActorLocation();
		FCollisionQueryParams Query(SCENE_QUERY_STAT(TBBenchFloor), false, &Actor);
		Query.AddIgnoredActors(Pawns);
		FHitResult Hit;
		const bool bFloor = World.LineTraceSingleByChannel(Hit, Center, Center - FVector(0., 0., FloorSearch), ECC_Visibility, Query);
		const double FloorZ = bFloor ? Hit.ImpactPoint.Z : Center.Z - Actor.GetSimpleCollisionHalfHeight();
		return FTransform(FRotator(0., Actor.GetActorRotation().Yaw, 0.), FVector(Center.X, Center.Y, FloorZ));
	};

	TArray<APlayerStart*> Starts;
	for (TActorIterator<APlayerStart> It(&World); It; ++It) Starts.Add(*It);
	// 毎回同じ場所を選ぶよう、名前の順に並べてから選ぶ。
	Starts.Sort([](const APlayerStart& A, const APlayerStart& B) { return A.GetName() < B.GetName(); });

	TArray<FTransform> Spots;
	if (Starts.IsEmpty())
	{
		const APlayerController* PC = World.GetFirstPlayerController();
		if (const APawn* Pawn = PC ? PC->GetPawn() : nullptr) Spots.Add(Feet(*Pawn));
	}
	else
	{
		// 散らばるよう、選んだ場所から一番遠いものを順に足す。
		TArray<APlayerStart*> Chosen{Starts[0]};
		while (Chosen.Num() < FMath::Min(MaxSpots, Starts.Num()))
		{
			APlayerStart* Farthest = nullptr;
			double FarthestDistance = -1.;
			for (APlayerStart* Start : Starts)
			{
				if (Chosen.Contains(Start)) continue;
				double Nearest = TNumericLimits<double>::Max();
				for (const APlayerStart* Picked : Chosen)
					Nearest = FMath::Min(Nearest, FVector::DistSquared(Start->GetActorLocation(), Picked->GetActorLocation()));
				if (Nearest > FarthestDistance)
				{
					FarthestDistance = Nearest;
					Farthest = Start;
				}
			}
			Chosen.Add(Farthest);
		}
		for (const APlayerStart* Start : Chosen) Spots.Add(Feet(*Start));
	}
	return Spots;
}

void UTBBenchmark::BeginView(int32 Index)
{
	Current = Index;
	// UI はあとから足されることがあるので、視点を移すたびに隠す（暖機の間なので記録には入らない）。
	HideWidgets();
	HoldView();
	bShotTaken = false;
	Step = EStep::Warmup;
	StepStarted = FPlatformTime::Seconds();
}

void UTBBenchmark::TakeShot()
{
	// どこを測ったか後で見られるよう、記録の前（暖機の間）に1枚撮る。
	// 視点を移したフレームは、カメラがもう前の視点で決まっているので、少し待ってから撮る。
	if (bShotTaken) return;
	bShotTaken = true;
	const FView& View = Views[Current];
	FScreenshotRequest::RequestScreenshot(
	    FString::Printf(TEXT("%s_spot%d_dir%d_%s.png"), *OutputStem, View.Spot, View.Direction, EyeName(View.bToy)), false, false);
}

void UTBBenchmark::HoldView()
{
	UWorld* World = TargetWorld.Get();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager || Views.IsEmpty()) return;
	if (PC->MyHUD) PC->MyHUD->bShowHUD = false;
	// 体の中から映さないよう、自分の画面にだけ映さない（相手の画面には出る）。出し直された体にも毎フレームかける。
	// 人間とおもちゃの見た目は子アクターで、HiddenActors は子アクターまでは隠さないので、一緒に足す。
	if (APawn* Pawn = PC->GetPawn())
	{
		TArray<AActor*> Body{Pawn};
		Pawn->GetAllChildActors(Body, true);
		for (AActor* Part : Body)
		{
			if (PC->HiddenActors.Contains(Part)) continue;
			PC->HiddenActors.Add(Part);
			HiddenBodies.Add(Part);
		}
	}
	UTBBenchCameraModifier* Override = Modifier.Get();
	if (!Override || Override->GetOwner() != PC->PlayerCameraManager)
	{
		Override = Cast<UTBBenchCameraModifier>(PC->PlayerCameraManager->AddNewCameraModifier(UTBBenchCameraModifier::StaticClass()));
		Modifier = Override;
	}
	if (!Override) return;
	Override->SetView(Views[Current].Location, Views[Current].Rotation, TB::Rules().Vision.FieldOfView);
}

UTBBenchmark::FSample UTBBenchmark::ReadSample()
{
	// stat unit と同じ出どころ。どれも直前のフレームの値。
	FSample Sample;
	Sample.Frame = float((FApp::GetCurrentTime() - FApp::GetLastTime()) * 1000.);
	Sample.Game = FPlatformTime::ToMilliseconds(GGameThreadTime);
	Sample.Render = FPlatformTime::ToMilliseconds(GRenderThreadTime);
	Sample.RHI = FPlatformTime::ToMilliseconds(GRHIThreadTime);
	Sample.GPU = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	return Sample;
}

void UTBBenchmark::Finish()
{
	const FString Map = MapNameOf(*TargetWorld.Get());
	FString Summary = Describe(*TargetWorld.Get());
	Summary += TEXT("Map,Spot,Direction,Eye,Samples,FrameMedian,FrameP95,Game,Render,RHI,GPU,Bound,Hitches\n");
	FString Frames = TEXT("Spot,Direction,Eye,Frame,Game,Render,RHI,GPU\n");
	TArray<FSample> All, Humans, Toys;
	for (const FView& View : Views)
	{
		const TCHAR* Eye = EyeName(View.bToy);
		Summary += Summarize(View.Samples, FString::Printf(TEXT("%s,%d,%d,%s"), *Map, View.Spot, View.Direction, Eye));
		for (const FSample& Sample : View.Samples)
			Frames += FString::Printf(TEXT("%d,%d,%s,%.2f,%.2f,%.2f,%.2f,%.2f\n"), View.Spot, View.Direction, Eye, Sample.Frame, Sample.Game,
			                          Sample.Render, Sample.RHI, Sample.GPU);
		All.Append(View.Samples);
		(View.bToy ? Toys : Humans).Append(View.Samples);
	}
	// Spot 0 はマップ全体。目の高さごとと、両方まとめた行。
	Summary += Summarize(Humans, FString::Printf(TEXT("%s,0,-1,%s"), *Map, EyeName(false)));
	Summary += Summarize(Toys, FString::Printf(TEXT("%s,0,-1,%s"), *Map, EyeName(true)));
	const FString Whole = Summarize(All, FString::Printf(TEXT("%s,0,-1,All"), *Map));
	Summary += Whole;
	Summary += DescribeMemory();

	const bool bSaved = FFileHelper::SaveStringToFile(Summary, *(OutputStem + TEXT(".csv")), FFileHelper::EEncodingOptions::ForceUTF8) &&
	                    FFileHelper::SaveStringToFile(Frames, *(OutputStem + TEXT("_frames.csv")));
	const FString Path = FPaths::ConvertRelativePathToFull(OutputStem + TEXT(".csv"));
	UE_LOG(LogToonStory, Display, TEXT("TBBench: 全体 %s"), *Whole.TrimEnd());
	UE_LOG(LogToonStory, Display, TEXT("TBBench: %s %s"), bSaved ? TEXT("書き出した") : TEXT("書き出せなかった"), *Path);

	Restore();
	if (bQuit) FPlatformMisc::RequestExit(false, TEXT("TBBench"));
}

void UTBBenchmark::Abort(const TCHAR* Reason)
{
	UE_LOG(LogToonStory, Warning, TEXT("TBBench: 中止（%s）"), Reason);
	Restore();
	if (bQuit) FPlatformMisc::RequestExit(false, TEXT("TBBench"));
}

void UTBBenchmark::Restore()
{
	// 記録の途中で止めたときも、Insights の区間を閉じる。
	// Shipping では TRACE_END_REGION が空になるので、波かっこで囲んで空の if にしない。
	if (bRegionOpen && Views.IsValidIndex(Current))
	{
		TRACE_END_REGION(*RegionName(Views[Current].Spot, Views[Current].Direction, Views[Current].bToy));
	}
	bRegionOpen = false;
	// 準備の前に止めたときは、何も変えていないので何も戻さない。
	RestorePlayer();
	RestoreSettings();
	if (UTBBenchCameraModifier* Override = Modifier.Get(); Override && Override->GetOwner())
		Override->GetOwner()->RemoveCameraModifier(Override);
	Modifier.Reset();
	Views.Reset();
	Step = EStep::Idle;
}

void UTBBenchmark::RestorePlayer()
{
	if (APlayerController* PC = LockedPlayer.Get())
	{
		PC->SetIgnoreMoveInput(false);
		PC->SetIgnoreLookInput(false);
		if (PC->MyHUD && Saved.bSaved) PC->MyHUD->bShowHUD = Saved.bShowHUD;
		for (const TWeakObjectPtr<AActor>& Part : HiddenBodies) PC->HiddenActors.Remove(Part.Get());
	}
	LockedPlayer.Reset();
	HiddenBodies.Reset();
	RestoreWidgets();
}

void UTBBenchmark::HideWidgets()
{
	TArray<UUserWidget*> Found;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(TargetWorld.Get(), Found, UUserWidget::StaticClass(), true);
	for (UUserWidget* Widget : Found)
	{
		if (!Widget->IsInViewport() || Widget->GetVisibility() == ESlateVisibility::Collapsed) continue;
		HiddenWidgets.Add({Widget, uint8(Widget->GetVisibility())});
		Widget->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UTBBenchmark::RestoreWidgets()
{
	// 計測中にほかが見え方を変えたものは、そちらを優先してさわらない。
	for (const FHiddenWidget& Hidden : HiddenWidgets)
		if (UUserWidget* Widget = Hidden.Widget.Get(); Widget && Widget->GetVisibility() == ESlateVisibility::Collapsed)
			Widget->SetVisibility(ESlateVisibility(Hidden.Visibility));
	HiddenWidgets.Reset();
}

void UTBBenchmark::SaveSettings(const APlayerController* PC)
{
	const auto Save = [](const TCHAR* Name, FSavedCVar& Out)
	{
		const IConsoleVariable* Var = FindCVar(Name);
		Out.Value = Var ? Var->GetString() : FString();
		Out.SetBy = Var ? uint32(Var->GetFlags() & ECVF_SetByMask) : uint32(ECVF_SetByConsole);
	};
	Save(TEXT("t.MaxFPS"), Saved.MaxFPS);
	Save(TEXT("r.VSync"), Saved.VSync);
	Save(TEXT("r.SecondaryScreenPercentage.GameViewport"), Saved.SecondaryScreenPercentage);
	Saved.bSmoothFrameRate = GEngine->bSmoothFrameRate;
	Saved.Resolution = FIntPoint(GSystemResolution.ResX, GSystemResolution.ResY);
	Saved.WindowMode = GSystemResolution.WindowMode;
	Saved.bShowHUD = !PC || !PC->MyHUD || PC->MyHUD->bShowHUD;
	Saved.bSaved = true;
}

void UTBBenchmark::RestoreSettings()
{
	if (!Saved.bSaved) return;
	Saved.bSaved = false;
	const auto Load = [](const TCHAR* Name, const FSavedCVar& In)
	{
		if (IConsoleVariable* Var = FindCVar(Name); Var && !In.Value.IsEmpty()) Var->Set(*In.Value, EConsoleVariableFlags(In.SetBy));
	};
	Load(TEXT("t.MaxFPS"), Saved.MaxFPS);
	Load(TEXT("r.VSync"), Saved.VSync);
	Load(TEXT("r.SecondaryScreenPercentage.GameViewport"), Saved.SecondaryScreenPercentage);
	if (GEngine) GEngine->bSmoothFrameRate = Saved.bSmoothFrameRate;
	if (Saved.Resolution.X > 0 && Saved.Resolution.Y > 0)
		FSystemResolution::RequestResolutionChange(Saved.Resolution.X, Saved.Resolution.Y, EWindowMode::ConvertIntToWindowMode(Saved.WindowMode));
}

FString UTBBenchmark::Describe(const UWorld& World) const
{
	const FIntPoint Size = GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport ? GEngine->GameViewport->Viewport->GetSizeXY()
	                                                                                           : FIntPoint::ZeroValue;
	const Scalability::FQualityLevels Quality = Scalability::GetQualityLevels();
	auto CVar = [](const TCHAR* Name)
	{
		const IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name);
		return Var ? Var->GetString() : FString(TEXT("?"));
	};
	return FString::Printf(
	    TEXT("# Map=%s Date=%s Build=%s RHI=%s GPU=%s\n")
	    TEXT("# Viewport=%dx%d ScreenPercentage=%s SecondaryScreenPercentage=%s AntiAliasingMethod=%s ViewDistance=%d Shadows=%d GI=%d Reflections=%d PostProcess=%d Textures=%d Effects=%d Foliage=%d\n")
	    TEXT("# 1方向%.1f秒（%.1f秒の暖機のあと）。値はミリ秒の中央値。FrameP95は遅いほうから5%%の値。Hitchesは%.0fmsを超えたフレームの数。\n"),
	    *MapNameOf(World), *FDateTime::Now().ToString(), LexToString(FApp::GetBuildConfiguration()), GDynamicRHI ? GDynamicRHI->GetName() : TEXT("?"),
	    *GRHIAdapterName, Size.X, Size.Y, *CVar(TEXT("r.ScreenPercentage.Default")),
	    *CVar(TEXT("r.SecondaryScreenPercentage.GameViewport")), *CVar(TEXT("r.AntiAliasingMethod")), Quality.ViewDistanceQuality, Quality.ShadowQuality,
	    Quality.GlobalIlluminationQuality, Quality.ReflectionQuality, Quality.PostProcessQuality, Quality.TextureQuality, Quality.EffectsQuality,
	    Quality.FoliageQuality, SecondsPerView, WarmupSeconds, HitchMilliseconds);
}

FString UTBBenchmark::DescribeMemory()
{
	// 全視点を回り終えた時点の値。テクスチャは Windows の VRAM（8GB）に効く。Mac はメモリが共有なので参考。
	constexpr double MB = 1024. * 1024.;
	FTextureMemoryStats Texture;
	RHIGetTextureMemoryStats(Texture);
	const FPlatformMemoryStats Process = FPlatformMemory::GetStats();
	return FString::Printf(TEXT("# Memory TextureStreamingMB=%.0f TextureOtherMB=%.0f TexturePoolMB=%.0f DedicatedVideoMB=%.0f ProcessMB=%.0f\n"),
	                       Texture.StreamingMemorySize / MB, Texture.NonStreamingMemorySize / MB, Texture.TexturePoolSize / MB,
	                       Texture.DedicatedVideoMemory / MB, Process.UsedPhysical / MB);
}

FString UTBBenchmark::Summarize(const TArray<FSample>& Samples, const FString& Prefix)
{
	auto Quantile = [&Samples](float FSample::*Field, float Q)
	{
		TArray<float> Values;
		for (const FSample& Sample : Samples) Values.Add(Sample.*Field);
		if (Values.IsEmpty()) return 0.f;
		Values.Sort();
		return Values[FMath::Clamp(FMath::RoundToInt(Q * (Values.Num() - 1)), 0, Values.Num() - 1)];
	};
	const float Frame = Quantile(&FSample::Frame, .5f);
	const float Game = Quantile(&FSample::Game, .5f);
	const float Render = Quantile(&FSample::Render, .5f);
	const float RHI = Quantile(&FSample::RHI, .5f);
	const float GPU = Quantile(&FSample::GPU, .5f);
	// 4つは同時に動くので、一番遅いものがフレームの長さを決める。描画スレッドは GPU を待つ時間も数えるので、
	// GPU がフレームの大半を使っていれば GPU とする。
	const TCHAR* Bound = GPU >= FMath::Max(Game, RHI) && GPU >= Frame * .8f ? TEXT("GPU")
	                   : Game >= FMath::Max(Render, RHI)                    ? TEXT("Game")
	                   : Render >= RHI                                      ? TEXT("Render")
	                                                                        : TEXT("RHI");
	const int32 Hitches = Samples.FilterByPredicate([](const FSample& Sample) { return Sample.Frame > HitchMilliseconds; }).Num();
	return FString::Printf(TEXT("%s,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%s,%d\n"), *Prefix, Samples.Num(), Frame, Quantile(&FSample::Frame, .95f), Game,
	                       Render, RHI, GPU, Bound, Hitches);
}

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs GTBBenchCommand(
    TEXT("TBBench"),
    TEXT("今のマップの重さを測って Saved/Benchmark に書き出す。TBBench [1方向の秒数=3] [quit]"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>& Args, UWorld* World)
    {
	    float Seconds = 3.f;
	    bool bQuitWhenDone = false;
	    for (const FString& Arg : Args)
	    {
		    if (Arg.Equals(TEXT("quit"), ESearchCase::IgnoreCase)) bQuitWhenDone = true;
		    else if (Arg.IsNumeric()) Seconds = FCString::Atof(*Arg);
	    }
	    UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
	    if (UTBBenchmark* Bench = Instance ? Instance->GetSubsystem<UTBBenchmark>() : nullptr) Bench->Start(World, Seconds, bQuitWhenDone);
	    else UE_LOG(LogToonStory, Warning, TEXT("TBBench: ゲームの中で実行してください"));
    }));
#endif
