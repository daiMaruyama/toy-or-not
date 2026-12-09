// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Character/TBCharacter.h"
#include "Character/TBMovement.h"
#include "Components/BoxComponent.h"
#include "Core/TBPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "Tests/AutomationCommon.h"
#include "Tests/TBTestMatch.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBToyPushTest, "ToonStory.Interaction.ToyPush",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FTBToyPushTest::RunTest(const FString&)
{
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	auto* State = World ? World->GetGameState<ATBGameState>() : nullptr;
	if (!TestNotNull(TEXT("Standalone match"), State) || World->GetNetMode() != NM_Standalone) return false;
	TBTest::FPlayingScope Playing(*State);
	TArray<AActor*> Fixtures;
	ON_SCOPE_EXIT { for (AActor* Actor : Fixtures) Actor->Destroy(); };
	auto MakeToy = [&](FVector Position)
	{
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Toy = World->SpawnActor<ATBCharacter>(Position, FRotator::ZeroRotator, Spawn);
		auto* Info = World->SpawnActor<ATBPlayerState>();
		Fixtures.Add(Toy);
		Fixtures.Add(Info);
		Info->Team = ETBTeam::Toy;
		Info->ToyState = ETBToyState::Free;
		Toy->SetPlayerState(Info);
		Toy->ApplyState();
		return Toy;
	};
	auto MakeBox = [&](FVector Position, bool bProp)
	{
		auto* Actor = World->SpawnActor<AActor>();
		Fixtures.Add(Actor);
		auto* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Box->SetBoxExtent(FVector(4, 12, 12));
		Box->SetWorldLocation(Position);
		Box->SetCollisionProfileName(bProp ? TEXT("PhysicsActor") : TEXT("BlockAll"));
		Box->RegisterComponent();
		if (bProp)
		{
			Box->ComponentTags.Add(TEXT("TBPushable"));
			Box->SetEnableGravity(false);
			Box->SetSimulatePhysics(true);
		}
		return Box;
	};
	const FVector Start(10000, 0, 10000);
	auto* Pusher = MakeToy(Start);
	auto* Ally = MakeToy(Start + FVector(25, 0, 0));
	Pusher->TBPS()->bFrozen = true;
	TestFalse(TEXT("Frozen toy cannot push"), Pusher->TryPush());
	Pusher->TBPS()->bFrozen = false;
	TestTrue(TEXT("Free toy can push its teammate"), Pusher->TryPush());
	TestTrue(TEXT("Teammate launched forward"), Ally->GetCharacterMovement()->PendingLaunchVelocity.X > 0);
	TestFalse(TEXT("Repeated push is rate limited"), Pusher->TryPush());

	const FVector PropLane = Start + FVector(0, 200, 0);
	auto* PropPusher = MakeToy(PropLane);
	auto* Prop = MakeBox(PropLane + FVector(32, 0, 0), true);
	auto* Passive = MakeBox(PropLane + FVector(0, 100, 0), true);
	auto* OtherPassive = MakeBox(PropLane + FVector(0, 160, 0), true);
	FHitResult Impact(Passive->GetOwner(), Passive, Passive->Bounds.Origin, -FVector::ForwardVector);
	auto* PropMovement = CastChecked<UTBMovement>(PropPusher->GetCharacterMovement());
	PropMovement->ApplyImpactPhysicsForces(Impact, FVector(500, 0, 0), FVector(200, 0, 0));
	// Different props remain pushable in the same frame (A, B, then A again).
	FHitResult OtherImpact(OtherPassive->GetOwner(), OtherPassive, OtherPassive->Bounds.Origin, -FVector::ForwardVector);
	PropMovement->ApplyImpactPhysicsForces(OtherImpact, FVector(500, 0, 0), FVector(200, 0, 0));
	PropMovement->ApplyImpactPhysicsForces(Impact, FVector(500, 0, 0), FVector(200, 0, 0));
	TestTrue(TEXT("Tagged physics prop can be pushed"), PropPusher->TryPush());
	// Chaos may consume queued impulses on the next simulation step.
	Fixtures.Remove(Prop->GetOwner());
	Fixtures.Remove(Passive->GetOwner());
	Fixtures.Remove(OtherPassive->GetOwner());
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.2f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Prop, Passive, OtherPassive]()
	{
		TestTrue(TEXT("Explicit push moves the prop forward"), Prop->GetPhysicsLinearVelocity().X > 0);
		TestTrue(TEXT("Ordinary toy contact nudges the prop without duplicate acceleration"),
			Passive->GetPhysicsLinearVelocity().X > 1.f && Passive->GetPhysicsLinearVelocity().X <= 66.f);
		TestTrue(TEXT("A second prop receives its own modest push in the same frame"),
			OtherPassive->GetPhysicsLinearVelocity().X > 1.f && OtherPassive->GetPhysicsLinearVelocity().X <= 66.f);
		Prop->GetOwner()->Destroy();
		Passive->GetOwner()->Destroy();
		OtherPassive->GetOwner()->Destroy();
		return true;
	}));

	const FVector WallLane = Start + FVector(0, 400, 0);
	auto* BehindWall = MakeToy(WallLane);
	MakeBox(WallLane + FVector(16, 0, 0), false);
	MakeBox(WallLane + FVector(36, 0, 0), true);
	TestFalse(TEXT("A wall blocks a nearby prop"), BehindWall->TryPush());
	// The passive human sweep must obey the same walls as an explicit toy push.
	auto HumanContact = [&](FVector Lane, bool bWall)
	{
		auto* Human = MakeToy(Lane);
		Human->TBPS()->Team = ETBTeam::Human;
		Human->ApplyState();
		if (bWall) MakeBox(Lane + FVector(16, 0, 0), false);
		auto* Target = MakeBox(Lane + FVector(36, 0, 0), true);
		auto* Move = CastChecked<UTBMovement>(Human->GetCharacterMovement());
		Move->Velocity = FVector(200, 0, 0);
		Move->PerformMovement(.05f);
		Fixtures.Remove(Target->GetOwner());
		return Target;
	};
	auto* BlockedProp = HumanContact(Start + FVector(0, 600, 0), true);
	auto* ExposedProp = HumanContact(Start + FVector(0, 800, 0), false);
	// Use the same mass for each pair to isolate team strength from the authored mass.
	TArray<UBoxComponent*> RoomProps;
	for (const bool bHuman : {false, true})
	{
		const FVector Lane = Start + FVector(0, bHuman ? 1600 : 1200, 0);
		auto* Pawn = MakeToy(Lane);
		if (bHuman) { Pawn->TBPS()->Team = ETBTeam::Human; Pawn->ApplyState(); }
		auto* Movement = CastChecked<UTBMovement>(Pawn->GetCharacterMovement());
		for (int32 Index = 0; Index < 3; ++Index)
		{
			auto* Part = MakeBox(Lane + FVector(32, Index * 70, 0), true);
			Part->ComponentTags.Add(Index == 2 ? TEXT("TBBumpProp") : TEXT("TBHandPushProp"));
			Part->SetMassOverrideInKg(NAME_None, Index == 2 ? .28f : 2.4f);
			Part->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			Part->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore);
			FHitResult Hit(Part->GetOwner(), Part, Part->Bounds.Origin, -FVector::ForwardVector);
			Movement->ApplyImpactPhysicsForces(Hit, FVector(500,0,0), FVector(160,0,0));
			Fixtures.Remove(Part->GetOwner());
			RoomProps.Add(Part);
		}
		TestTrue(TEXT("Intentional push reaches the heavy prop"), Pawn->TryPush());
	}
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.2f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, RoomProps]()
	{
		TestTrue(TEXT("Both teams can push deliberately, with a stronger human push"),
			RoomProps[0]->GetPhysicsLinearVelocity().X > 1 && RoomProps[3]->GetPhysicsLinearVelocity().X > RoomProps[0]->GetPhysicsLinearVelocity().X);
		TestTrue(TEXT("Brushing a hand-push prop leaves it still for either team"),
			RoomProps[1]->GetPhysicsLinearVelocity().IsNearlyZero() && RoomProps[4]->GetPhysicsLinearVelocity().IsNearlyZero());
		TestTrue(TEXT("Light props respond to both teams, more strongly to the human"),
			RoomProps[2]->GetPhysicsLinearVelocity().X > 1 && RoomProps[5]->GetPhysicsLinearVelocity().X > RoomProps[2]->GetPhysicsLinearVelocity().X);
		for (auto* Part : RoomProps) Part->GetOwner()->Destroy();
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.2f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, BlockedProp, ExposedProp]()
	{
		TestTrue(TEXT("Human contact cannot push through a wall"), BlockedProp->GetPhysicsLinearVelocity().IsNearlyZero());
		TestTrue(TEXT("Unobstructed human contact still pushes the prop"), ExposedProp->GetPhysicsLinearVelocity().X > 0);
		BlockedProp->GetOwner()->Destroy();
		ExposedProp->GetOwner()->Destroy();
		return true;
	}));
	return true;
}
#endif
