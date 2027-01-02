// Copyright (c) 2026 Mochilist. All Rights Reserved.
#include "TBPushableProps.h"
#include "Character/TBCharacterGeometry.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "PhysicsEngine/BodySetup.h"

void TBPushableProps::ConfigureCharacterCollision(UStaticMeshComponent& Part)
{
	const UStaticMesh* Mesh = Part.GetStaticMesh();
	// Compare placed dimensions in the mesh's own axes so tipping a can doesn't change its class.
	const FVector Extent = Mesh ? Mesh->GetBounds().BoxExtent * Part.GetComponentScale().GetAbs() : FVector::ZeroVector;
	const double Width = Extent.X + Extent.Y + Extent.Z - Extent.GetMax() - Extent.GetMin();
	const bool bYieldsToToy = Mesh && Width <= TBCharacterGeometry::ToyRadius + UE_KINDA_SMALL_NUMBER &&
		Extent.GetMax() <= TBCharacterGeometry::ToyHalfHeight + UE_KINDA_SMALL_NUMBER;
	Part.SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	// 押し方のタグは接触時の力だけを変える。大きな荷物はおもちゃの通り抜けを防ぐ。
	Part.SetCollisionResponseToChannel(ECC_GameTraceChannel1, bYieldsToToy ? ECR_Ignore : ECR_Block);
	Part.SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Part.CanCharacterStepUpOn = ECB_No;
	// 段差の乗り越えとは別に、車輪などを接地面にすると体重が掛かり、押し返されて床に沈む。
	Part.SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.f));
}

TBPushableProps::ESelection TBPushableProps::SelectionForLevel(const ULevel& Level)
{
	const FString Name = Level.GetOutermost()->GetName();
	if (Name.EndsWith(TEXT("TB_StylizedHouse")) || Name.EndsWith(TEXT("TB_ToyWorldDemoExpanded")))
		return ESelection::TaggedOrReviewedMesh;
	if (Name.EndsWith(TEXT("MapleInterior")) || Name.EndsWith(TEXT("CornerBedroomInterior")) || Name.EndsWith(TEXT("MapleRafters")) ||
	    Name.EndsWith(TEXT("TB_MapleHouse")) || Name.EndsWith(TEXT("TB_CornerFlat")) || Name.EndsWith(TEXT("TB_MapleAttic")))
		return ESelection::TaggedOnly;
	return ESelection::None;
}

bool TBPushableProps::TryEnable(AStaticMeshActor& Prop, ESelection Selection)
{
	if (Selection == ESelection::None) return false;
	auto* Part = Prop.GetStaticMeshComponent();
	if (!Part || Part->ComponentHasTag(TEXT("TBPushableConfigured")) || Part->ComponentHasTag(TEXT("TBFixedProp")) ||
	    Prop.ActorHasTag(TEXT("TBFixedProp")) || Prop.GetAttachParentActor() ||
	    Prop.GetClass() != AStaticMeshActor::StaticClass()) return false;
	// Shared storage-room displays and gameplay Blueprints remain authored scenery.
	const bool bAuthoredPushable = Part->ComponentHasTag(TEXT("TBPushable"));
	if (!bAuthoredPushable && Selection == ESelection::TaggedOnly) return false;
	const UStaticMesh* Mesh = Part->GetStaticMesh();
	if (!Mesh) return false;
	static const TSet<FString> KitchenNames = {
		TEXT("SM_FoodCan01"), TEXT("SM_FoodCan02"), TEXT("SM_FoodCan03"), TEXT("SM_FoodCan04"),
		TEXT("SM_FoodCan05"), TEXT("SM_FoodCan06"), TEXT("SM_FoodCan07"), TEXT("SM_FoodCan08"), TEXT("SM_FoodCan09"),
		TEXT("SM_Cereal_Box"), TEXT("SM_Cereal_Box_B"), TEXT("SM_Cereal_Box_C"), TEXT("SM_Timer"),
		TEXT("SM_Kitchen_Props_B_Cookie_Jar"), TEXT("SM_Glass_Jar_A"), TEXT("SM_Bathroom_Water_Glass"), TEXT("SM_Bread")
	};
	static const TSet<FString> ToyNames = {
		TEXT("SM_Plastic_Truck_01"), TEXT("SM_ToyCar_01"), TEXT("SM_Wooden_Typewriter"),
		TEXT("SM_Battery_01"), TEXT("SM_Battery_02"), TEXT("SM_Gamepad02"), TEXT("SM_Remote_Control_01"),
		TEXT("SM_Train_01"), TEXT("SM_Train_02"), TEXT("SM_Train_03"), TEXT("SM_Tractor_01"), TEXT("SM_Tractor_02"),
		TEXT("SM_Cassette01"), TEXT("SM_Cassette02"), TEXT("SM_Cassette03"), TEXT("SM_Paint_01"),
		TEXT("SM_Apple01"), TEXT("SM_Banana01"), TEXT("SM_Orange01"), TEXT("SM_Thermos"), TEXT("SM_Thread_01")
	};
	if (!bAuthoredPushable)
	{
		const FString Package = Mesh->GetOutermost()->GetName();
		if (!(Package.StartsWith(TEXT("/Game/StylizedKitchen/Meshes/")) && KitchenNames.Contains(Mesh->GetName())) &&
		    !(Package.StartsWith(TEXT("/Game/ToyWorld/Meshes/")) && ToyNames.Contains(Mesh->GetName()))) return false;
	}
	const auto* Body = Mesh->GetBodySetup();
	if (!Body || Body->AggGeom.GetElementCount() == 0 || Body->GetCollisionTraceFlag() == CTF_UseComplexAsSimple ||
	    (!bAuthoredPushable && Part->Bounds.BoxExtent.GetMax() > 35.)) return false;

	// A client's first replicated physics state can arrive before GameState::BeginPlay.
	// Still apply tags/collision in that order, without putting a moving replicated body to sleep.
	// bRepPhysics is transient: an authored simulating body alone is not a received snapshot.
	const bool bReceivedSnapshot = Prop.GetNetMode() == NM_Client && Prop.GetReplicatedMovement().bRepPhysics;
	const bool bReceivedPhysics = bReceivedSnapshot ||
		(Part->IsSimulatingPhysics() && (!Part->GetPhysicsLinearVelocity().IsNearlyZero() ||
		 !Part->GetPhysicsAngularVelocityInRadians().IsNearlyZero()));
	// This state is consumed when Chaos creates the body, which can follow BeginPlay.
	// A sleep command alone can be overwritten by the initial awake state.
	const bool bStartAsleep = !bReceivedPhysics ||
		(bReceivedSnapshot && Prop.GetReplicatedMovement().bSimulatedPhysicSleep);
	if (bStartAsleep) Part->BodyInstance.bStartAwake = false;
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetCanEverAffectNavigation(false);
	Part->ComponentTags.AddUnique(TEXT("TBPushable"));
	Part->ComponentTags.AddUnique(TEXT("TBPushableConfigured"));
	if (!bAuthoredPushable) Part->ComponentTags.AddUnique(TEXT("TBRuntimePushable"));
	Part->SetCollisionProfileName(TEXT("PhysicsActor"));
	ConfigureCharacterCollision(*Part);
	// Existing props retain their authored mass (House uses 2 kg, Demo uses 1 kg).
	if (!bAuthoredPushable) Part->SetMassOverrideInKg(NAME_None, 1.f);
	Part->SetLinearDamping(.6f);
	Part->SetAngularDamping(2.f);
	Part->SetUseCCD(true);
	// Adjacent authored decorative meshes may have overlapping collision hulls.
	// Preserve that initial contact instead of injecting a separating impulse at startup.
	// Normal movement still resolves collisions after a player pushes the body.
	Part->SetMaxDepenetrationVelocity(NAME_None, 0.f);
	Part->SetEnableGravity(true);
	Part->SetSimulatePhysics(true);
	// Keep the authored arrangement and avoid spending physics time on untouched props.
	if (bStartAsleep) Part->PutRigidBodyToSleep();
	Prop.bStaticMeshReplicateMovement = true;
	if (Prop.GetNetMode() != NM_Client)
	{
		Prop.SetReplicates(true);
		Prop.SetReplicateMovement(true);
	}
	return true;
}
