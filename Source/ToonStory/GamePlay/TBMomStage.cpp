// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "GamePlay/TBMomStage.h"
#include "Audio/TBAudioSubsystem.h"
#include "Character/TBCharacter.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ATBMomStage::ATBMomStage()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bAllowTickOnDedicatedServer = false;
	auto* Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("Hall"));
	Bounds->InitBoxExtent({650, 700, 450});
	Bounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Bounds->SetCollisionResponseToAllChannels(ECR_Ignore);
	Bounds->SetGenerateOverlapEvents(false);
	SetRootComponent(Bounds);
	auto* Exposure = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Exposure"));
	Exposure->SetupAttachment(Bounds);
	Exposure->bUnbound = false;
	Exposure->Priority = 1000.f;
	auto& Settings = Exposure->Settings;
	Settings.bOverride_AutoExposureMethod = true;
	Settings.AutoExposureMethod = AEM_Manual;
	Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Settings.AutoExposureApplyPhysicalCameraExposure = false;
	Settings.bOverride_AutoExposureBias = true;
	Settings.AutoExposureBias = 0.f;
	Settings.bOverride_MotionBlurAmount = true;
	Settings.MotionBlurAmount = 0.f;
	auto* Floor = CreateDefaultSubobject<UBoxComponent>(TEXT("ToyFloor"));
	Floor->SetupAttachment(Bounds);
	Floor->InitBoxExtent({300, 690, 10});
	Floor->SetRelativeLocation({-300, 0, -10});
	Floor->SetCollisionProfileName(TEXT("BlockAll"));
	Floor->SetGenerateOverlapEvents(false);

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Model(TEXT("/Game/child_test_2/mesh/unreal_file"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Reaction(TEXT("/Game/Cinematics/Animation/A_TitleChildSurprise"));
	Surprise = Reaction.Object;
	Child = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Reaction"));
	Child->SetupAttachment(Bounds);
	Child->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Child->SetSkeletalMesh(Model.Object);
	Child->SetRelativeLocationAndRotation({-338, 420, 0}, FRotator(0, -90, 0));
	Child->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	if (Model.Object)
	{
		const auto Box = Model.Object->GetBounds();
		const double Scale = 125. / FMath::Max(1., Box.BoxExtent.Z * 2.);
		Child->SetRelativeScale3D(FVector(Scale));
		Child->AddLocalOffset(FVector(0, 0, (Box.BoxExtent.Z - Box.Origin.Z) * Scale));
	}
	BuildRoom();
}

// X正方向が玄関の外。扉の回転軸は素材のピボットに依存させない。
void ATBMomStage::BuildRoom()
{
	auto Part = [this](FName Name, const TCHAR* Path, FVector Center, FVector Size, double Yaw = 0.)
	{
		auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		ConstructorHelpers::FObjectFinder<UStaticMesh> Asset(Path);
		if (!Asset.Object) return Mesh;
		Mesh->SetStaticMesh(Asset.Object);
		const FBox Box = Asset.Object->GetBoundingBox();
		if (Name == TEXT("Door") && Box.GetSize().Y > Box.GetSize().X)
		{
			Swap(Size.X, Size.Y);
			Yaw = 0.;
		}
		if (Name == TEXT("Door")) Yaw += 180.;
		const FVector Scale = Size / Box.GetSize().ComponentMax(FVector(.01));
		const FRotator Rotation(0, Yaw, 0);
		Mesh->SetRelativeScale3D(Scale);
		Mesh->SetRelativeLocationAndRotation(Center - Rotation.RotateVector(Box.GetCenter() * Scale), Rotation);
		return Mesh;
	};
	const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube");
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Planks(TEXT("/Game/Cinematics/TitleStory/Room/MI_TS_WoodFloor"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paper(TEXT("/Game/Cinematics/TitleStory/Room/MI_TS_Wallpaper"));
	auto Panel = [&](FName Name, FVector Center, FVector Size)
	{
		auto* Surface = Part(Name, Cube, Center, Size);
		if (Planks.Object) Surface->SetMaterial(0, Planks.Object);
	};
	Panel(TEXT("Parquet"), {-70,0,-4}, {1100,1400,8});
	Panel(TEXT("LeftJamb"), {-3,-65,106}, {14,10,212});
	Panel(TEXT("RightJamb"), {-3,65,106}, {14,10,212});
	Panel(TEXT("Lintel"), {-3,0,217}, {14,140,10});
	Panel(TEXT("LeftBase"), {-3,-377,7}, {12,614,14});
	Panel(TEXT("RightBase"), {-3,377,7}, {12,614,14});
	auto Wall = [&](FName Name, FVector Center, FVector Size)
	{
		auto* Surface = Part(Name, Cube, Center, Size);
		if (Paper.Object) Surface->SetMaterial(0, Paper.Object);
		return Surface;
	};
	Wall(TEXT("LeftWall"), {4,-380,180}, {8,640,360});
	Wall(TEXT("RightWall"), {4,380,180}, {8,640,360});
	Wall(TEXT("TopWall"), {4,0,286}, {8,120,148});
	// 閉じた扉による遮蔽判定が開いた直後に残らないよう、奥の壁とママは玄関全体の範囲で判定する。
	Wall(TEXT("BackWall"), {340,0,180}, {8,1400,360})->bUseAttachParentBound = true;
	Wall(TEXT("HallEnd"), {-500,0,180}, {8,1400,360});
	Wall(TEXT("West"), {-80,-620,180}, {880,8,360});
	Wall(TEXT("East"), {-80,620,180}, {880,8,360});
	Part(TEXT("Ceiling"), Cube, {0,0,355}, {1400,1600,10});
	Backdrop = Part(TEXT("Backdrop"), Cube, {-365, 0, 66}, {6, 580, 132});
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Plain(TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
	if (Plain.Object) Backdrop->SetMaterial(0, Plain.Object);
	Part(TEXT("Mat"), TEXT("/Game/ToyWorld/Meshes/SM_Carpet"), {-276,0,.1}, {160,380,.3});
	Part(TEXT("Ball"), TEXT("/Game/ToyWorld/Meshes/SM_BasketBall"), {-315,-64,14}, {28,28,28});
	Part(TEXT("Puzzle"), TEXT("/Game/ToyWorld/Meshes/SM_PuzzleCube"), {-318,64,14}, {28,28,28}, 24.);
	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(RootComponent);
	Hinge->SetRelativeLocation({-3,-60,0});
	auto* Leaf = Part(TEXT("Door"), TEXT("/Game/BuildingMeshes/SM_DemoEntrance_DoubleFace"), {0,60,106}, {120,6,212}, 90.);
	Leaf->SetupAttachment(Hinge);

	Mom = CreateDefaultSubobject<USceneComponent>(TEXT("MomPivot"));
	Mom->SetupAttachment(RootComponent);
	Mom->SetRelativeLocation({72,0,0});
	auto* Model = Part(TEXT("Mom"), TEXT("/Game/Cinematics/TitleStory/Mom/SM_Mom_LOD2"), {0,0,92}, {92,50,184}, 113.);
	Model->SetupAttachment(Mom);
	Mom->bUseAttachParentBound = true;
	Model->bUseAttachParentBound = true;
	AddLights();
}

void ATBMomStage::AddLights()
{
	const FVector Lamps[] = {{-96, 48, 179}, {123, -51, 165}, {-256, 410, 120}, {-191, 16, 76}};
	for (int32 i = 0; i < UE_ARRAY_COUNT(Lamps); ++i)
	{
		auto* Light = CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("StageLight%d"), i));
		Light->SetupAttachment(RootComponent);
		Light->SetRelativeLocation(Lamps[i]);
		Light->SetLightColor(i ? FLinearColor(1.f,.84f,.67f) : FLinearColor(1.f,.94f,.86f));
		Light->SetMobility(EComponentMobility::Movable);
		Light->bUseInverseSquaredFalloff = false;
		Light->SetIntensity(i == 3 ? 11.f : 8.f);
		Light->SetAttenuationRadius(i < 2 ? 420.f : 360.f);
		Light->SetSourceRadius(32.f);
	}
}

void ATBMomStage::PlaceToys(const ATBGameState& State)
{
	TArray<ATBCharacter*> Toys;
	for (TActorIterator<ATBCharacter> It(GetWorld()); It; ++It)
		if (State.DidPlayerWin(It->TBPS())) Toys.Add(*It);
	Toys.Sort([](const ATBCharacter& A, const ATBCharacter& B) { return A.TBPS()->GetPlayerId() < B.TBPS()->GetPlayerId(); });
	const FRotator Face(0, 0, 0);
	for (int32 i = 0; i < Toys.Num(); ++i)
	{
		auto* Toy = Toys[i];
		Toy->UnCrouch();
		auto* Movement = Toy->GetCharacterMovement();
		Movement->UnCrouch(false);
		Movement->StopMovementImmediately();
		const double Slot = i - .5 * (Toys.Num() - 1);
		const FVector Spot(-276, Slot * 39., Toy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.);
		Toy->SetActorLocationAndRotation(GetActorLocation() + Spot, Face, false, nullptr, ETeleportType::TeleportPhysics);
		if (auto* Controller = Toy->GetController()) Controller->SetControlRotation(Face);
		Toy->ForceNetUpdate();
	}
}

void ATBMomStage::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	if (auto* Tint = Backdrop->CreateDynamicMaterialInstance(0))
		Tint->SetVectorParameterValue(TEXT("Color"), FLinearColor(.025f, .34f, .48f));
	if (!Surprise) return;
	Child->PlayAnimation(Surprise, false);
	Child->SetPlayRate(0.f);
}

void ATBMomStage::React(float SinceCut)
{
	// 前屈みの導入を飛ばし、顔を上げる区間を再生する。
	if (Surprise) Child->SetPosition(FMath::Min(1.6f + SinceCut, Surprise->GetPlayLength()), false);
	const float Shock = FMath::SmoothStep(0.f, .18f, SinceCut) * (1.f - .18f * FMath::SmoothStep(.4f, 1.f, SinceCut));
	Child->SetMorphTarget(TEXT("Jaw_Open"), Shock);
	Child->SetMorphTarget(TEXT("Mouth_Drop_Lower"), .8f * Shock);
	Child->SetMorphTarget(TEXT("Mouth_Shrug_Upper"), .44f * Shock);
	for (const FName Name : {FName(TEXT("Eye_Wide_L")), FName(TEXT("Eye_Wide_R")),
	                         FName(TEXT("Brow_Raise_Inner_L")), FName(TEXT("Brow_Raise_Inner_R")),
	                         FName(TEXT("Brow_Raise_Outer_L")), FName(TEXT("Brow_Raise_Outer_R"))})
		Child->SetMorphTarget(Name, Shock);
}

void ATBMomStage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const auto* State = TB::GS(GetWorld());
	if (!State || State->Phase != ETBPhase::Results || State->ResultStyle != ETBResultStyle::MomArrival) return;
	using namespace TB::MomShot;
	const float Time = State->ResultElapsed();
	if (Time >= FreeTimeStart)
	{
		Mom->SetVisibility(false, true);
		Child->SetVisibility(false);
		Child->SetComponentTickEnabled(false);
		SetActorTickEnabled(false);
		return;
	}
	if (Time >= ReactionStart)
	{
		React(Time - ReactionStart);
		return;
	}
	Hinge->SetRelativeRotation(FRotator(0, DoorAngle(Time), 0));
	// 開く勢いに合わせて敷居に踏み込み、正面で立ち止まる。
	const float Step = FMath::SmoothStep(OpenStart, 1.25f, Time);
	Mom->SetRelativeLocation({72. - 41. * Step, 0, 0});
	if (!bDoorHeard && Time >= OpenStart)
	{
		bDoorHeard = true;
		if (auto* Audio = UGameInstance::GetSubsystem<UTBAudioSubsystem>(GetGameInstance()))
			Audio->PlayTimedCue(ETBSoundEvent::EntranceDoor, Time - OpenStart);
	}
}

bool ATBMomStage::ShowEntry(APlayerController& Player, const ATBGameState& State, TWeakObjectPtr<ACameraActor>& Camera)
{
	TActorIterator<ATBMomStage> Stage(Player.GetWorld());
	if (!Stage || !Stage->HasActorBegunPlay()) return false;
	if (!Camera.IsValid()) Camera = Player.GetWorld()->SpawnActor<ACameraActor>();
	if (!Camera.IsValid()) return false;
	using namespace TB::MomShot;
	const float Time = State.ResultElapsed();
	const bool Reaction = Time >= ReactionStart;
	FVector Eye, Aim;
	if (Reaction)
	{
		// 同じカメラをカットで移動し、頭の揺れを追い過ぎないように寄る。
		const float Zoom = FMath::SmoothStep(0.f, .26f, Time - ReactionStart);
		Aim = Stage->Child->GetComponentLocation() + FVector(16, 5, 104);
		Eye = Aim + FVector(57. - 12. * Zoom, 9, -15);
	}
	else
	{
		const float Push = FMath::SmoothStep(.35f, 1.75f, Time);
		const float Since = FMath::Max(0.f, Time - OpenEnd);
		const float Kick = FMath::Sin(Since * 69.f) * FMath::Exp(-Since * 12.f);
		// おもちゃの目線から手元と足元に寄り、扉の反動でも顔を画角に入れない。
		Aim = Stage->GetActorLocation() + FVector(0, 0, 60. + 2. * Kick);
		Eye = Stage->GetActorLocation() + FVector(-245. + 22. * Push, 0, 46.);
	}
	// 直前のカットの履歴を引き継がず、顔の輪郭を保つ。
	if (Player.PlayerCameraManager && (Player.GetViewTarget() != Camera.Get() ||
	    FVector::DistSquared(Eye, Camera->GetActorLocation()) > FMath::Square(200.)))
		Player.PlayerCameraManager->SetGameCameraCutThisFrame();
	Camera->SetActorLocationAndRotation(Eye, (Aim - Eye).Rotation());
	auto* Lens = Camera->GetCameraComponent();
	Lens->SetFieldOfView(Reaction ? 62.f : 55.f);
	// 共有の照明やワールドの色は変えず、子どもを撮るカットだけ墨と紙の明暗に寄せる。
	Lens->PostProcessBlendWeight = Reaction ? 1.f : 0.f;
	auto& Ink = Lens->PostProcessSettings;
	Ink.bOverride_ColorSaturation = true;
	Ink.ColorSaturation = FVector4(1, 1, 1, 0);
	Ink.bOverride_ColorContrast = true;
	Ink.ColorContrast = FVector4(1, 1, 1, 1.95);
	Ink.bOverride_ColorGain = true;
	Ink.ColorGain = FVector4(1, 1, 1, 1.7);
	Ink.bOverride_BloomIntensity = true;
	Ink.BloomIntensity = 0.f;
	if (Player.GetViewTarget() != Camera.Get()) Player.SetViewTarget(Camera.Get());
	return Player.GetViewTarget() == Camera.Get();
}
