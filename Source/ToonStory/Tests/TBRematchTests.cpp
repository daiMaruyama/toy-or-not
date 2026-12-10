// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/TBTestMatch.h"
#include "Character/TBCharacter.h"
#include "Core/TBController.h"
#include "Core/TBGameMode.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Data/TBRuleData.h"
#include "GamePlay/TBBox.h"
#include "GamePlay/TBBoxTV.h"
#include "GamePlay/TBPickup.h"
#include "GamePlay/Items/TBItemSpawnDirector.h"
#include "GamePlay/Items/TBItemSpawnPoint.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBRematchTest, "ToonStory.Match.Rematch",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FTBRematchTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::Game && Context.World()->GetAuthGameMode<ATBGameMode>())
		{
			World = Context.World();
			break;
		}
	}
	if (!TestNotNull(TEXT("Run in a standalone game world"), World))
	{
		return false;
	}
	if (!TestEqual(TEXT("Isolated test requires standalone"), World->GetNetMode(), NM_Standalone))
	{
		return false;
	}
	auto* Mode = World->GetAuthGameMode<ATBGameMode>();
	auto* State = World->GetGameState<ATBGameState>();
	auto* Host = Cast<ATBController>(World->GetFirstPlayerController());
	if (!TestNotNull(TEXT("Game state"), State) || !TestNotNull(TEXT("Host"), Host))
	{
		return false;
	}
	auto* Second = Cast<ATBController>(UGameplayStatics::CreatePlayer(World, -1, true));
	if (!TestNotNull(TEXT("Second player"), Second))
	{
		return false;
	}
	auto* HostInfo = Host->GetPlayerState<ATBPlayerState>();
	auto* ToyInfo = Second->GetPlayerState<ATBPlayerState>();
	if (!HostInfo || !ToyInfo)
	{
		AddError(TEXT("Both players require PlayerState"));
		UGameplayStatics::RemovePlayer(Second, true);
		return false;
	}
	const auto OriginalSettings = State->Settings;
	FTBSettings Rules;
	Rules.Humans = 1;
	Rules.Toys = 1;
	Rules.Duration = 60;
	Rules.RequiredItems = 5;
	Mode->SetRules(Host, Rules);
	HostInfo->Preference = ETBTeam::Human;
	ToyInfo->Preference = ETBTeam::Toy;
	const FString MapName = World->GetMapName();
	auto* ItemSpawns = Mode->FindComponentByClass<UTBItemSpawnDirector>();
	const bool HasItemPoints = !!TActorIterator<ATBItemSpawnPoint>(World);
	for (int32 Round = 0; Round < 3; ++Round)
	{
		Mode->StartRound(Host);
		TestEqual(TEXT("Ready is required each round"), State->Phase, ETBPhase::Lobby);
		if (ItemSpawns) TestEqual(TEXT("Failed start never spawns random items"), ItemSpawns->GetSpawnedCount(), 0);
		HostInfo->bReady = true;
		ToyInfo->bReady = true;
		Mode->StartRound(Host);
		TestEqual(TEXT("Round starts"), State->Phase, ETBPhase::Playing);
		if (TestNotNull(TEXT("Round owns item spawner"), ItemSpawns) && HasItemPoints && TB::Rules().RandomItems.bEnabled)
			TestEqual(TEXT("Successful start creates configured random items"), ItemSpawns->GetSpawnedCount(), TB::Rules().RandomItems.SpawnCount);
		Mode->AdvancePreparationClockForTest(0);
		TestFalse(TEXT("Server released preparation before normal round fixture"), State->IsPreparing());
		Mode->ReturnToLobby(Host);
		TestEqual(TEXT("Cannot reset an active match"), State->Phase, ETBPhase::Playing);
		auto* Human = Cast<ATBCharacter>(Host->GetPawn());
		auto* Toy = Cast<ATBCharacter>(Second->GetPawn());
		if (!Human || !Toy || !State->Box)
		{
			AddError(TEXT("Round requires both characters and a box"));
			break;
		}
		// Cover collection, boxed/frozen toys, and an attached toy at match end.
		ToyInfo->ToyState = Round == 0 ? ETBToyState::Boxed : ETBToyState::Carried;
		ToyInfo->bFrozen = true;
		ToyInfo->Items = 3;
		if (Round > 0)
		{
			Human->CarriedToy = Toy;
			Toy->Carrier = Human;
			Toy->OnRep_Carrier();
		}
		Toy->ItemProgress = .75f;
		Human->GrabEnds = World->GetTimeSeconds() + 100;
		Human->StoreStarted = World->GetTimeSeconds();
		for (TActorIterator<ATBPickup> It(World); It; ++It)
		{
			It->bTaken = true;
			It->OnRep_Taken();
			Toy->ContactItem = *It;
		}
		State->Collected = 3;
		State->BoxedCount = 1;
		Mode->Finish(ETBWinner::Humans, TEXT("Rematch regression"), Round == 2);
		State->Box->RescueProgress = .8f;
		State->Box->Rescuers = 2;
		const auto FinishedPhase = State->Phase;
		Mode->ReturnToLobby(nullptr);
		TestEqual(TEXT("Unauthorised reset rejected"), State->Phase, FinishedPhase);
		Host->TBLobby();
		TestEqual(TEXT("Returns to lobby"), State->Phase, ETBPhase::Lobby);
		if (ItemSpawns) TestEqual(TEXT("Returning to lobby removes random items"), ItemSpawns->GetSpawnedCount(), 0);
		TestEqual(TEXT("Map retained"), World->GetMapName(), MapName);
		TestEqual(TEXT("Members retained"), State->PlayerArray.Num(), 2);
		TestTrue(TEXT("Host identity retained"), Host->GetPlayerState<ATBPlayerState>() == HostInfo);
		TestTrue(TEXT("Toy identity retained"), Second->GetPlayerState<ATBPlayerState>() == ToyInfo);
		TestEqual(TEXT("Rules retained"), State->Settings.RequiredItems, Rules.RequiredItems);
		TestEqual(TEXT("Preference retained"), ToyInfo->Preference, ETBTeam::Toy);
		TestEqual(TEXT("Winner cleared"), State->Winner, ETBWinner::None);
		TestTrue(TEXT("Reason cleared"), State->Reason.IsEmpty());
		TestEqual(TEXT("Timer cleared"), State->EndTime, 0.0);
		TestEqual(TEXT("Collected count cleared"), State->Collected, 0);
		TestEqual(TEXT("Boxed count cleared"), State->BoxedCount, 0);
		TestEqual(TEXT("Rescue progress cleared"), State->Box->RescueProgress, 0.f);
		TestEqual(TEXT("Rescuers cleared"), State->Box->Rescuers, 0);
		for (auto* Controller : {Host, Second})
		{
			const auto* Info = Controller->GetPlayerState<ATBPlayerState>();
			auto* Pawn = Cast<ATBCharacter>(Controller->GetPawn());
			TestFalse(TEXT("Ready cleared"), Info->bReady);
			TestFalse(TEXT("Frozen cleared"), Info->bFrozen);
			TestEqual(TEXT("Team unassigned"), Info->Team, ETBTeam::None);
			TestEqual(TEXT("Toy free"), Info->ToyState, ETBToyState::Free);
			TestEqual(TEXT("Player items cleared"), Info->Items, 0);
			if (TestNotNull(TEXT("Pawn respawned"), Pawn))
			{
				TestTrue(TEXT("Fresh pawn"), Pawn != Human && Pawn != Toy);
				TestTrue(TEXT("Carry and contact cleared"), !Pawn->Carrier && !Pawn->CarriedToy && !Pawn->ContactItem);
				TestEqual(TEXT("Collection progress cleared"), Pawn->ItemProgress, 0.f);
				TestEqual(TEXT("Grab timer cleared"), Pawn->GrabEnds, 0.0);
				TestFalse(TEXT("Interaction cleared"), Pawn->bHoldingInteract || Pawn->bRescuing);
				Controller->PlayerTick(0.f);
				TestTrue(TEXT("Lobby camera restored"),
				         Controller->GetViewTarget()->ActorHasTag(TEXT("TBLobbyCamera")));
			}
		}
		for (TActorIterator<ATBPickup> It(World); It; ++It)
		{
			TestFalse(TEXT("Pickup available again"), It->bTaken || It->IsHidden());
			TestEqual(TEXT("Pickup contact restored"), It->Contact->GetCollisionEnabled(),
			          ECollisionEnabled::QueryOnly);
		}
		APawn* LobbyPawn = Host->GetPawn();
		Host->TBLobby();
		TestTrue(TEXT("Duplicate return is ignored"), Host->GetPawn() == LobbyPawn);
	}
	UGameplayStatics::RemovePlayer(Second, true);
	State->Settings = OriginalSettings;
	return !HasAnyErrors();
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBStorageHoldTest, "ToonStory.Match.StorageHold",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FTBStorageHoldTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::Game && Context.World()->GetNetMode() == NM_Standalone)
		{
			World = Context.World();
		}
	}
	if (!TestNotNull(TEXT("Standalone game world"), World))
	{
		return false;
	}
	auto* Mode = World->GetAuthGameMode<ATBGameMode>();
	auto* State = World->GetGameState<ATBGameState>();
	auto* Host = Cast<ATBController>(World->GetFirstPlayerController());
	if (!Mode || !State || !Host || !State->Box)
	{
		return false;
	}
	const auto OriginalSettings = State->Settings;
	auto* Second = Cast<ATBController>(UGameplayStatics::CreatePlayer(World, -1, true));
	if (!TestNotNull(TEXT("Toy player created"), Second))
	{
		return false;
	}
	// Keep one toy free so the storage/rescue scenario remains a live match.
	auto* Rescuer = Cast<ATBController>(UGameplayStatics::CreatePlayer(World, -1, true));
	if (!TestNotNull(TEXT("Free toy participant created"), Rescuer)) return false;
	Rescuer->GetPlayerState<ATBPlayerState>()->Preference = ETBTeam::Toy;
	Rescuer->GetPlayerState<ATBPlayerState>()->bReady = true;
	FTBSettings Rules = OriginalSettings;
	Rules.Humans = 1;
	Rules.Toys = 2;
	Rules.Duration = 120;
	Mode->SetRules(Host, Rules);
	auto* HostInfo = Host->GetPlayerState<ATBPlayerState>();
	auto* ToyInfo = Second->GetPlayerState<ATBPlayerState>();
	HostInfo->Preference = ETBTeam::Human;
	ToyInfo->Preference = ETBTeam::Toy;
	HostInfo->bReady = true;
	ToyInfo->bReady = true;
	Mode->StartRound(Host);
	Mode->AdvancePreparationClockForTest(0);
	TestFalse(TEXT("Server released preparation before storage fixture"), State->IsPreparing());
	auto* Human = Cast<ATBCharacter>(Host->GetPawn());
	auto* Toy = Cast<ATBCharacter>(Second->GetPawn());
	auto* Box = State->Box.Get();
	// 箱の正面中央から収納する。
	const FVector Approach(-80, 0, 65);
	const FVector Near = Box->GetActorTransform().TransformPosition(Approach);
	Human->SetActorLocation(Near, false, nullptr, ETeleportType::TeleportPhysics);
	const FRotator StorageView = (Box->GetActorTransform().TransformPosition(FVector(-10, 0, 60)) - Human->GetPawnViewLocation()).Rotation();
	Host->SetControlRotation(StorageView);
	Human->CarriedToy = Toy;
	Toy->Carrier = Human;
	Toy->SetToyState(ETBToyState::Carried);
	Toy->OnRep_Carrier();
	TestEqual(TEXT("Storage takes three seconds"), TB::Rules().Box.StoreSeconds, 3.f);
	TestTrue(TEXT("Box front accepts storage"), Box->CanStoreFrom(Human));
	Human->RequestInteract();
	TestEqual(TEXT("Holding E starts storage"), ToyInfo->ToyState, ETBToyState::Storing);
	Human->StoreStarted = World->GetTimeSeconds() - 1;
	Human->ReleaseInteract();
	TestEqual(TEXT("Release cancels without dropping"), ToyInfo->ToyState, ETBToyState::Carried);
	TestTrue(TEXT("Toy remains attached"), Toy->Carrier == Human && Human->CarriedToy == Toy);
	TestEqual(TEXT("Cancelled progress cleared"), Human->StoreStarted, -1.0);
	World->Tick(LEVELTICK_All, .2f); // Respect the real interact-request cooldown.
	Human->RequestInteract();
	TestEqual(TEXT("Facing box starts a new storage attempt"), ToyInfo->ToyState, ETBToyState::Storing);
	Human->StoreStarted = World->GetTimeSeconds() - 2;
	Host->SetControlRotation(StorageView + FRotator(0, 180, 0));
	Human->Tick(0);
	TestEqual(TEXT("Looking away resets storage progress"), Human->StoreStarted, -1.0);
	TestEqual(TEXT("Looking away keeps the toy carried"), ToyInfo->ToyState, ETBToyState::Carried);
	Human->RequestInteract();
	TestEqual(TEXT("Cannot start storage facing away"), Human->StoreStarted, -1.0);
	Host->SetControlRotation(StorageView);
	World->Tick(LEVELTICK_All, .2f);
	Human->RequestInteract();
	Human->SetActorLocation(Box->GetActorTransform().TransformPosition(FVector(-500, 0, 65)), false, nullptr,
	                        ETeleportType::TeleportPhysics);
	Human->Tick(0);
	TestEqual(TEXT("Leaving box cancels storage"), ToyInfo->ToyState, ETBToyState::Carried);
	TestEqual(TEXT("Leaving box resets timer"), Human->StoreStarted, -1.0);
	World->Tick(LEVELTICK_All, .2f);
	Human->SetActorLocation(Near, false, nullptr, ETeleportType::TeleportPhysics);
	Human->RequestInteract();
	Human->StoreStarted = World->GetTimeSeconds() - 2.9;
	Human->Tick(0);
	TestEqual(TEXT("Not stored before three seconds"), ToyInfo->ToyState, ETBToyState::Storing);
	Human->StoreStarted = World->GetTimeSeconds() - 3.01;
	Human->Tick(0);
	TestEqual(TEXT("Stored after continuous three-second hold"), ToyInfo->ToyState, ETBToyState::Boxed);
	TestFalse(TEXT("Successful storage clears carry links"), Human->CarriedToy || Toy->Carrier);
	const UBoxComponent* DropArea = ATBBox::FindDropArea(World);
	if (DropArea)
	{
		// 落下エリアがある部屋では、必ずその中へ落ちる。
		const FVector Local = DropArea->GetComponentTransform().InverseTransformPosition(Toy->GetActorLocation());
		const FVector Extent = DropArea->GetUnscaledBoxExtent();
		TestTrue(TEXT("Storage drops into the drop area"), FBox(-Extent, Extent).ExpandBy(1.f).IsInside(Local));
		auto* Movement = Toy->GetCharacterMovement();
		const FVector DropPosition = Toy->GetActorLocation();
		for (int32 Frame = 0; Frame < 120; ++Frame)
		{
			Movement->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr);
		}
		const FVector LandingInRoom = Box->StorageRoom->GetComponentTransform().InverseTransformPosition(
		    Movement->CurrentFloor.HitResult.ImpactPoint);
		TestTrue(FString::Printf(TEXT("Stored toy lands inside the box room (drop %s, end %s, mode %s, support %s, local impact %s)"),
		    *DropPosition.ToCompactString(), *Toy->GetActorLocation().ToCompactString(), *Movement->GetMovementName(),
		    *GetNameSafe(Movement->CurrentFloor.HitResult.GetComponent()), *LandingInRoom.ToCompactString()),
		    Toy->GetActorLocation().Z < DropPosition.Z && Movement->IsMovingOnGround() &&
		    Movement->CurrentFloor.IsWalkableFloor() && Box->StorageRoomBounds().ExpandBy(3.).IsInsideOrOn(LandingInRoom));
	}
	else
	{
		const FVector RoomPosition =
		    Box->StorageRoom->GetComponentTransform().InverseTransformPosition(Toy->GetActorLocation());
		bool bInStorageSlot = false;
		for (int32 Slot = 0; Slot < ATBBox::StorageSlotCount; ++Slot)
		{
			// 回転した部屋の座標変換による丸め誤差を許容する。
			bInStorageSlot |= RoomPosition.Equals(ATBBox::StorageSlot(Slot), .1);
		}
		TestTrue(TEXT("Storage teleports to the separate room"), bInStorageSlot);
	}
	TestTrue(TEXT("Storage destination is separate from the visible chest"),
	         FVector::Dist(Toy->GetActorLocation(), Box->GetActorLocation()) > 800.f);
	TestFalse(TEXT("Stored toy cannot rescue itself through the chest wall"), Box->InRange(Toy));
	TestEqual(TEXT("Free rescuer keeps the match playing after storage"), State->Phase, ETBPhase::Playing);
	// 落下エリアとテレビがある部屋では、入った瞬間に本人の画面がテレビの方を向く。
	// 運搬カメラの解除（視点を水平に戻す）より先にテレビがTickしても、解除の後に見上げる向きになる。
	if (TActorIterator<ATBBoxTV> TV(World); DropArea && TV)
	{
		TestTrue(TEXT("Carry view is still active right after storage"), Toy->IsCarryViewActive());
		TV->Tick(0);
		Toy->Tick(0);
		TV->Tick(0);
		// 向きは、本人の目（カメラ）の位置から画面の中心へ。運搬カメラの解除のあとでも、その向きになる。
		const FVector ToScreen = (TV->ScreenCenter() - Toy->Camera->GetComponentLocation()).GetSafeNormal();
		const FVector Facing = Second->GetControlRotation().Vector();
		TestTrue(TEXT("Arrival aims at the screen center from the eye after the carry view is released"),
		         FVector::DotProduct(ToScreen, Facing) > .999f);
		auto AimDot = [&]
		{
			const FVector Wanted = (TV->ScreenCenter() - Toy->Camera->GetComponentLocation()).GetSafeNormal();
			return FVector::DotProduct(Wanted, Second->GetControlRotation().Vector());
		};
		auto Restart = [&]
		{
			TV->bFacedArrival = false;
			TV->ArrivalFaceStart = -1;
			Second->SetControlRotation(FRotator::ZeroRotator);
		};
		// 落下エリアが埋まって壁際の予備位置に収納された場合も、そこからテレビの画面の中心を向く。
		Restart();
		Toy->SetActorLocation(Box->StorageRoom->GetComponentTransform().TransformPosition(ATBBox::StorageSlot(0)), false, nullptr, ETeleportType::TeleportPhysics);
		TV->Tick(0);
		TestTrue(TEXT("A toy stored at a fallback slot aims at the screen center"), AimDot() > .999f);
		TestTrue(TEXT("Aiming at the fallback slot started the follow timer"), TV->ArrivalFaceStart >= 0);
		// 位置が遅れて届く（まだ箱の外）間は向かず、待っている時間は上限に数えない。届いてから向く。
		Restart();
		Toy->SetActorLocation(FVector(-4000, 0, 500), false, nullptr, ETeleportType::TeleportPhysics);
		TV->Tick(0);
		World->Tick(LEVELTICK_All, 2.5f);
		TV->Tick(0);
		TestTrue(TEXT("Waiting for the position does not turn the view"), Second->GetControlRotation().IsNearlyZero());
		TestFalse(TEXT("Waiting longer than the limit does not finish the facing"), TV->bFacedArrival);
		TestTrue(TEXT("The follow timer has not started while waiting"), TV->ArrivalFaceStart < 0);
		Toy->SetActorLocation(Box->StorageRoom->GetComponentTransform().TransformPosition(ATBBox::StorageSlot(0)), false, nullptr, ETeleportType::TeleportPhysics);
		TV->Tick(0);
		TestTrue(TEXT("Once the position arrives the view aims at the screen center"), AimDot() > .999f);
	}
	Box->ReleasePrisoners();
	TestEqual(TEXT("Rescue moves stored toy outside the chest"), ToyInfo->ToyState, ETBToyState::Free);
	TestTrue(TEXT("Rescue destination is in front of the chest"),
	         Box->GetActorTransform().InverseTransformPosition(Toy->GetActorLocation()).X < 0);
	if (State->Phase == ETBPhase::Playing)
	{
		Mode->Finish(ETBWinner::Humans, TEXT("Storage test cleanup"), false);
	}
	Mode->ReturnToLobby(Host);
	UGameplayStatics::RemovePlayer(Second, true);
	UGameplayStatics::RemovePlayer(Rescuer, true);
	State->Settings = OriginalSettings;
	return !HasAnyErrors();
}
#endif
