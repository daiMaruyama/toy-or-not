// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "GamePlay/Items/TBEscapeExit.h"
#include "GamePlay/TBRoundAchievements.h"
#include "GamePlay/Items/TBEscapeVehicle.h"
#include "Character/TBCharacter.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBGameMode.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ATBEscapeExit::ATBEscapeExit()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	ExitArea = CreateDefaultSubobject<UBoxComponent>(TEXT("ExitArea"));
	SetRootComponent(ExitArea);
	ExitArea->SetBoxExtent(FVector(100, 100, 100));
	ExitArea->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ExitArea->SetCollisionResponseToAllChannels(ECR_Overlap);
	Marker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Marker"));
	Marker->SetupAttachment(ExitArea);
	Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Marker->SetGenerateOverlapEvents(false);
	Marker->SetCanEverAffectNavigation(false);
	DoorFlap = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorFlap"));
	DoorFlap->SetupAttachment(ExitArea);
	DoorFlap->SetMobility(EComponentMobility::Movable);
	DoorFlap->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DoorFlap->SetGenerateOverlapEvents(false);
	DoorFlap->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Gate(TEXT("/Game/ToyWorld/Meshes/SM_Central_Gates.SM_Central_Gates"));
	if (Gate.Succeeded())
	{
		Marker->SetStaticMesh(Gate.Object);
	}
	// 既定は門を抜けて少し先の脇、車の高さ。マップごとにレベルで動かせる。
	ResultOrigin = CreateDefaultSubobject<USceneComponent>(TEXT("ResultOrigin"));
	ResultOrigin->SetupAttachment(ExitArea);
	ResultCamera = CreateDefaultSubobject<USceneComponent>(TEXT("ResultCamera"));
	ResultCamera->SetupAttachment(ResultOrigin);
	const FVector CameraAt(250, 70, 35);
	ResultCamera->SetRelativeLocation(CameraAt);
	ResultCamera->SetRelativeRotation((FVector(-150, 0, 20) - CameraAt).Rotation());
	Lineup = CreateDefaultSubobject<USceneComponent>(TEXT("Lineup"));
	Lineup->SetupAttachment(ResultOrigin);
	Lineup->SetRelativeLocation(FVector(-250, 0, 0));
	Lineup->SetRelativeRotation(FRotator(0, 180, 0));
	RefreshAppearance();
}

void ATBEscapeExit::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshAppearance();
}

void ATBEscapeExit::BeginPlay()
{
	Super::BeginPlay();
	RefreshAppearance();
}

void ATBEscapeExit::RefreshAppearance()
{
	// 子の手動調整を保ち、保存済みインスタンスの判定高さに演出全体を合わせる。
	ResultOrigin->SetRelativeLocation(FVector(0, 0, -ExitArea->GetUnscaledBoxExtent().Z));
	if (const UStaticMesh* Gate = Marker->GetStaticMesh())
	{
		// 門の通過方向を +X に向け、出口範囲の幅と底面に揃える。
		const FBox Bounds = Gate->GetBoundingBox();
		const FVector Extent = ExitArea->GetUnscaledBoxExtent();
		const float Scale = Extent.Y * 2.f / FMath::Max(1.f, float(Bounds.GetSize().X));
		const FRotator Rotation(0, 90, 0);
		const FVector Center = Rotation.RotateVector(Bounds.GetCenter() * Scale);
		Marker->SetRelativeRotation(Rotation);
		Marker->SetRelativeScale3D(FVector(Scale));
		const float DepthOffset = DoorFlap && DoorFlap->GetStaticMesh() ? 0.f : -Center.X;
		Marker->SetRelativeLocation(FVector(DepthOffset, -Center.Y, -Extent.Z - Bounds.Min.Z * Scale));
	}
}

FVector ATBEscapeExit::ResultPassPoint() const
{
	// カメラの横を抜けきったところ。門の中心線の上、床の高さ。
	const FTransform Gate = ExitArea->GetComponentTransform();
	const FVector Local = Gate.InverseTransformPosition(ResultCamera->GetComponentLocation());
	const double PassX = DoorFlap->GetStaticMesh() ? FMath::Max(Local.X + 120., 100.) : Local.X + 120.;
	return Gate.TransformPosition(FVector(PassX, 0, -ExitArea->GetUnscaledBoxExtent().Z));
}

FTransform ATBEscapeExit::LineupSpot(int32 Index, int32 Count) const
{
	const FTransform Center(Lineup->GetComponentRotation(), Lineup->GetComponentLocation());
	const float Offset = (Index - (FMath::Max(Count, 1) - 1) * .5f) * 80.f;
	return FTransform(Center.GetRotation(), Center.TransformPosition(FVector(0, Offset, 0)));
}

FTransform ATBEscapeExit::ParkSpot() const
{
	// 列の後ろ（門の側）に、門へ向けて止める。
	const FTransform Center(Lineup->GetComponentRotation(), Lineup->GetComponentLocation());
	return FTransform(ExitArea->GetComponentQuat(), Center.TransformPosition(FVector(-160, 0, 0)));
}

void ATBEscapeExit::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	auto* Match = TB::GS(GetWorld());
	const bool Hinged = DoorFlap->GetStaticMesh() != nullptr;
	const bool Escaping = Match && Match->bEscapePhase && Match->Phase == ETBPhase::Playing && Match->Remaining() > 0.f;
	ATBEscapeVehicle* Passing = nullptr;
	if (HasAuthority())
	{
		// 扉が開く前に車が出口を抜けても、乗員がいれば通過を取りこぼさない。
		Passing = Escaping ? VehicleAwaitingFlap.Get() : nullptr;
		if (Passing && Passing->Passengers.IsEmpty()) Passing = nullptr;
		bool Open = false;
		if (Escaping || (Hinged && Match && Match->bVehicleEscapeResult))
		{
			for (TActorIterator<ATBEscapeVehicle> It(GetWorld()); It; ++It)
			{
				if (It->Passengers.IsEmpty() || (!Escaping && !It->IsResultDriving())) continue;
				if (Hinged)
				{
					const FVector Local = ExitArea->GetComponentTransform().InverseTransformPosition(It->GetActorLocation());
					const FVector Extent = ExitArea->GetUnscaledBoxExtent();
					// Hold the flap up from the approach until the rear wheels have cleared the door.
					Open |= Local.X >= -170.f && Local.X <= 65.f &&
					    FMath::Abs(Local.Y) < Extent.Y + 25.f && FMath::Abs(Local.Z) < Extent.Z + 18.f;
				}
				if (!Passing && Escaping && ExitArea->IsOverlappingActor(*It)) Passing = *It;
			}
		}
		VehicleAwaitingFlap = Hinged ? Passing : nullptr;
		Open |= VehicleAwaitingFlap.IsValid();
		if (bFlapOpen != Open)
		{
			bFlapOpen = Open;
			ForceNetUpdate();
		}
	}
	if (Hinged)
	{
		constexpr float Raised = 83.f;
		const float Next = FMath::FInterpConstantTo(FlapAngle, bFlapOpen ? Raised : 0.f, DeltaSeconds, 200.f);
		if (FlapAngle != Next) DoorFlap->SetRelativeRotation(FRotator(-Next, 0, 0));
		FlapAngle = Next;
		if (FlapAngle < Raised - 3.f) return;
	}
	if (!Passing) return;
	for (ATBCharacter* Toy : Passing->Passengers)
	{
		if (!IsValid(Toy) || !Toy->TBPS()) continue;
		Match->EscapedPlayers.AddUnique(Toy->TBPS());
		if (Passing->IsDriver(Toy))
			if (auto* Achievements = UTBRoundAchievements::Find(GetWorld()))
				Achievements->Award(Toy->TBPS(), ETBAchievement::DriverEscape);
	}
	Match->bVehicleEscapeResult = true;
	if (auto* Mode = GetWorld()->GetAuthGameMode<ATBGameMode>()) Mode->Finish(ETBWinner::Toys, TEXT("乗り物で脱出！"));
}

void ATBEscapeExit::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBEscapeExit, bFlapOpen);
}
