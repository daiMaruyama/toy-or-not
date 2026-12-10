// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "GamePlay/Items/TBMotionSensorLight.h"
#include "Character/TBCharacter.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Data/TBMotionSensorLightData.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GamePlay/Items/TBDecoyToy.h"
#include "GamePlay/TBLocalIllumination.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UI/TBUIText.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float ScanInterval = .1f;
}

ATBMotionSensorLight::ATBMotionSensorLight()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Mesh->SetStaticMesh(Cylinder.Object);
	Mesh->SetRelativeLocation(FVector(0, 0, 4));
	Mesh->SetRelativeScale3D(FVector(.22f, .22f, .08f));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InteractionPoint->SetRelativeLocation(FVector(0, 0, 9));

	PointLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("SensorLight"));
	PointLight->SetupAttachment(Root);
	PointLight->SetRelativeLocation(FVector(0, 0, 12));
	PointLight->SetMobility(EComponentMobility::Movable);
	PointLight->SetVisibility(false);
	SensorData = TSoftObjectPtr<UTBMotionSensorLightData>(
	    FSoftObjectPath(TEXT("/Game/Data/DA_MotionSensorLight.DA_MotionSensorLight")));
}

const UTBMotionSensorLightData& ATBMotionSensorLight::Data() const
{
	return LoadedData ? *LoadedData : *GetDefault<UTBMotionSensorLightData>();
}

void ATBMotionSensorLight::BeginPlay()
{
	Super::BeginPlay();
	DisplayName = TBText::Get(TEXT("Item.MotionSensorLight"));
	LoadedData = SensorData.LoadSynchronous();
	for (auto& Action : Actions) Action.MaxDistance = FMath::Max(1.f, Data().InteractionDistance);
	PointLight->SetAttenuationRadius(FMath::Max(1.f, Data().Radius));
	PointLight->SetIntensity(FMath::Max(0.f, Data().Intensity));
	OnRep_Lit();
	if (HasAuthority())
	{
		ArmedAt = GetWorld()->GetTimeSeconds() + FMath::Max(0.f, Data().ArmSeconds);
		GetWorldTimerManager().SetTimer(ScanTimer, this, &ATBMotionSensorLight::Scan, ScanInterval, true);
	}
}

void ATBMotionSensorLight::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(ScanTimer);
	if (auto* Lights = GetWorld()->GetSubsystem<UTBLocalIllumination>()) Lights->SetActive(PointLight, false);
	Super::EndPlay(Reason);
}

void ATBMotionSensorLight::OnPickedUp()
{
	SetLit(false);
}

void ATBMotionSensorLight::OnPlaced()
{
	ArmedAt = GetWorld()->GetTimeSeconds() + FMath::Max(0.f, Data().ArmSeconds);
	LitUntil = 0;
	SetLit(false);
}

bool ATBMotionSensorLight::Reaches(const FVector& Position, const AActor* Target) const
{
	const FVector Origin = PointLight->GetComponentLocation();
	return FVector::DistSquared(Origin, Position) <= FMath::Square(FMath::Max(1.f, Data().Radius)) &&
	    TB::ClearPath(this, Target, Origin, Position);
}

void ATBMotionSensorLight::Scan()
{
	const auto* State = TB::GS(GetWorld());
	if (!State || State->Phase != ETBPhase::Playing || State->IsPreparing() || IsCarried())
	{
		LitUntil = 0;
		SetLit(false);
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < ArmedAt) return;
	bool bDetected = false;
	for (TActorIterator<ATBCharacter> It(GetWorld()); It; ++It)
	{
		const auto* Player = It->TBPS();
		if (Player && Player->Team == ETBTeam::Toy && Player->ToyState == ETBToyState::Free &&
		    !It->GetVelocity().IsNearlyZero() && Reaches(It->GetActorLocation(), *It))
		{
			bDetected = true;
			break;
		}
	}
	if (!bDetected)
	{
		for (TActorIterator<ATBDecoyToy> It(GetWorld()); It; ++It)
		{
			if (It->bWalking && Reaches(It->GetInteractionLocation(), *It))
			{
				bDetected = true;
				break;
			}
		}
	}
	if (bDetected) LitUntil = Now + FMath::Max(.1f, Data().LightSeconds);
	SetLit(Now < LitUntil);
}

void ATBMotionSensorLight::SetLit(bool bOn)
{
	if (bLit == bOn) return;
	bLit = bOn;
	OnRep_Lit();
	ForceNetUpdate();
}

void ATBMotionSensorLight::OnRep_Lit()
{
	PointLight->SetVisibility(bLit);
	if (auto* Lights = GetWorld()->GetSubsystem<UTBLocalIllumination>())
	{
		Lights->SetActive(PointLight, bLit && Data().bOverridesDarkness && Data().Intensity > 0.f);
	}
}

void ATBMotionSensorLight::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBMotionSensorLight, bLit);
}
