// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBRoomLighting.h"
#include "TBRuleMath.h"
#include "Core/TBLobbySettings.h"
#include "GamePlay/TBBoxEscapeCourse.h"
#include "GamePlay/TBLocalIllumination.h"
#include "Data/TBRuleData.h"
#include "Components/BoxComponent.h"
#include "Components/LightComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/Light.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

void ATBRoomLighting::TurnOnAll(UWorld* World)
{
	for (TActorIterator<ATBRoomLighting> Room(World); Room; ++Room)
		if (!Room->bLightsOn) Room->SetLightsOn(true);
}

// 照射範囲の奥に余裕を持たせ、画面外から手前を照らす光も残す。
// カメラごとのフェードはレンダラーが行う。スイッチや照度判定には触れない。
static void ConfigureFixtureFade(ALight& Fixture)
{
	auto* Light = Cast<ULocalLightComponent>(Fixture.GetLightComponent());
	if (!Light || Light->Mobility != EComponentMobility::Movable || Light->MaxDrawDistance > 0.f ||
		Light->AttenuationRadius <= 0.f || Fixture.GetAttachParentActor()) return;

	constexpr float FadeCm = 250.f;
	// UE 5.8 の低・中画質では描画距離とフェード幅が共に半分になる。
	// プレイ中に画質を変えても、照射半径に入る前にフェードを終える。
	constexpr float MinDistanceScale = .5f;
	const float EndCm = FMath::Max(1000.f, Light->AttenuationRadius / MinDistanceScale + FadeCm);
	Light->SetMaxDistanceFadeRange(FadeCm);
	Light->SetMaxDrawDistance(EndCm);
}

void ATBRoomLighting::ApplyStageLightRanges(ULevel& Level)
{
	struct FFixtureRange
	{
		FName ActorName;
		float MaxRadiusCm;
		float MaxOuterConeDegrees = 0.f;
	};
	// Scope to placed fixtures. Box-room lighting, character lights and newly authored lights keep their own ranges.
	static const FFixtureRange HouseLights[] = {
		{TEXT("PointLight2"), 2000.f}, {TEXT("PointLight3"), 2000.f}, {TEXT("PointLight4"), 2000.f},
		{TEXT("RectLight5"), 900.f}, {TEXT("RectLight_1"), 900.f},
		{TEXT("SpotLight5"), 900.f, 80.f}, {TEXT("SpotLight6"), 900.f, 80.f}, {TEXT("SpotLight7"), 900.f, 80.f},
		{TEXT("SpotLight_0"), 0.f, 80.f},
		{TEXT("SpotLight2_4"), 900.f}, {TEXT("SpotLight3"), 900.f}
	};
	static const FFixtureRange DemoLights[] = {
		{TEXT("PointLight_1"), 650.f}, {TEXT("RectLight_0"), 650.f},
		{TEXT("RectLight_1"), 650.f}, {TEXT("RectLight_2"), 650.f}
	};
	const FString Package = UWorld::RemovePIEPrefix(Level.GetOutermost()->GetName());
	TConstArrayView<FFixtureRange> Fixtures;
	if (Package == TEXT("/Game/Maps/TB_StylizedHouse")) Fixtures = HouseLights;
	else if (Package == TEXT("/Game/Maps/TB_ToyWorldDemoExpanded")) Fixtures = DemoLights;

	for (const FFixtureRange& Fixture : Fixtures)
	{
		const ALight* Light = FindObjectFast<ALight>(&Level, Fixture.ActorName);
		auto* LocalLight = Light ? Cast<ULocalLightComponent>(Light->GetLightComponent()) : nullptr;
		if (!LocalLight) continue;
		if (Fixture.MaxRadiusCm > 0.f && LocalLight->AttenuationRadius > Fixture.MaxRadiusCm)
		{
			// SetAttenuationRadius skips registered static fixtures. These stages use dynamic lighting only.
			LocalLight->AttenuationRadius = Fixture.MaxRadiusCm;
			LocalLight->MarkRenderStateDirty();
		}
		// Near-hemispherical spot projections stretch shadow texels across the floor.
		if (Fixture.MaxOuterConeDegrees > 0.f)
		{
			auto* Spot = Cast<USpotLightComponent>(LocalLight);
			if (Spot && Spot->OuterConeAngle > Fixture.MaxOuterConeDegrees && Spot->InnerConeAngle < Fixture.MaxOuterConeDegrees)
				Spot->SetOuterConeAngle(Fixture.MaxOuterConeDegrees);
		}
	}
	// 最終的な照射半径を使う。住宅のサブレベルも対象にし、箱内室は除く。
	if (Package == ATBBoxEscapeCourse::SharedRoomPackage ||
	    !TBLobbySettings::IsPlayableStageId(TBLobbySettings::StageIndex(Level.GetWorld()))) return;
	for (AActor* Actor : Level.Actors)
		if (auto* Fixture = Cast<ALight>(Actor)) ConfigureFixtureFade(*Fixture);
}

ATBRoomLighting::ATBRoomLighting()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("RoomBounds"));
	SetRootComponent(Bounds);
	Bounds->SetBoxExtent(FVector(400, 400, 200));
	Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bounds->SetGenerateOverlapEvents(false);
}

void ATBRoomLighting::BeginPlay()
{
	Super::BeginPlay();
	InitializeFixtures();
	if (HasAuthority()) bLightsOn = bInitiallyLightsOn;
	OnRep_LightsOn();
}

void ATBRoomLighting::InitializeFixtures()
{
	if (GetNetMode() == NM_DedicatedServer) return;

	// These scalar parameters control emissive output in the existing fixture materials.
	static const FName EmissionParameters[] = {
		TEXT("EmissiveLevel"), TEXT("EmissiveMaskLevel"), TEXT("Emissive_Power_Base"),
		TEXT("EmmisivePower"), TEXT("Illum_Intensity"), TEXT("EmissionStrength"),
	};
	for (AActor* Fixture : Fixtures)
	{
		if (!IsValid(Fixture)) continue;
		TInlineComponentArray<ULocalLightComponent*> LocalLights(Fixture);
		for (ULocalLightComponent* Light : LocalLights)
		{
			if (Light->IsVisible()) FixtureLights.AddUnique(Light);
		}

		TInlineComponentArray<UMeshComponent*> Meshes(Fixture);
		for (UMeshComponent* Mesh : Meshes)
		{
			for (int32 Index = 0; Index < Mesh->GetNumMaterials(); ++Index)
			{
				UMaterialInterface* Material = Mesh->GetMaterial(Index);
				if (!Material) continue;
				TMap<FName, float> LitValues;
				for (const FName Parameter : EmissionParameters)
				{
					float Value = 0.f;
					if (Material->GetScalarParameterValue(FMaterialParameterInfo(Parameter), Value) && Value != 0.f)
						LitValues.Add(Parameter, Value);
				}
				if (LitValues.IsEmpty()) continue;
				if (UMaterialInstanceDynamic* Dynamic = Mesh->CreateDynamicMaterialInstance(Index))
				{
					FTBRoomFixtureEmission& Emission = FixtureEmissions.AddDefaulted_GetRef();
					Emission.Material = Dynamic;
					Emission.LitValues = MoveTemp(LitValues);
				}
			}
		}
	}
}

void ATBRoomLighting::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBRoomLighting, bLightsOn);
}

void ATBRoomLighting::SetLightsOn(bool bOn)
{
	if (!HasAuthority()) return;
	bLightsOn = bOn;
	OnRep_LightsOn();
	ForceNetUpdate();
}

void ATBRoomLighting::ResetLighting()
{
	SetLightsOn(bInitiallyLightsOn);
}

void ATBRoomLighting::OnRep_LightsOn()
{
	for (ALight* Light : Lights)
	{
		if (IsValid(Light) && Light->GetLightComponent())
		{
			Light->GetLightComponent()->SetVisibility(bLightsOn);
		}
	}
	for (const auto& FixtureLight : FixtureLights)
	{
		if (ULightComponent* Light = FixtureLight.Get()) Light->SetVisibility(bLightsOn);
	}
	for (const FTBRoomFixtureEmission& Fixture : FixtureEmissions)
	{
		for (const TPair<FName, float>& Parameter : Fixture.LitValues)
		{
			Fixture.Material->SetScalarParameterValue(Parameter.Key, bLightsOn ? Parameter.Value : 0.f);
		}
	}
}

bool ATBRoomLighting::Contains(const FVector& Position) const
{
	const FVector Local = Bounds->GetComponentTransform().InverseTransformPosition(Position);
	const FVector Extent = Bounds->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
}

bool ATBRoomLighting::ProtectsFromGaze(const UWorld* World, const FVector& ToyPosition, const FVector& HumanPosition,
    const AActor* IlluminatedActor)
{
	if (!World) return false;
	bool bInDarkRoom = false;
	const double DistanceSquared = FVector::DistSquared(ToyPosition, HumanPosition);
	for (TActorIterator<ATBRoomLighting> It(World); It; ++It)
	{
		if (!It->Contains(ToyPosition)) continue;
		if (!TBRuleMath::DarknessProtects(It->bLightsOn, DistanceSquared, TB::Rules().Vision.DarkProtectionDistanceMeters)) return false;
		bInDarkRoom = true;
	}
	if (!bInDarkRoom) return false;
	const auto* LocalLight = World->GetSubsystem<UTBLocalIllumination>();
	return !LocalLight || !LocalLight->Illuminates(ToyPosition, IlluminatedActor);
}
