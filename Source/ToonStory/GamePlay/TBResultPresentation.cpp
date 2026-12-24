// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "GamePlay/TBResultPresentation.h"
#include "Character/TBCharacter.h"
#include "Core/TBGameState.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBPlayerState.h"
#include "Core/TBLobbySettings.h"
#include "Data/TBCinematicShots.h"
#include "Data/TBPresentationData.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GamePlay/Items/TBEscapeVehicle.h"
#include "GamePlay/Items/TBEscapeExit.h"
#include "GamePlay/Items/TBGardenDrive.h"
#include "GamePlay/TBBoxLid.h"
#include "GamePlay/TBMomStage.h"
#include "GamePlay/TBDummyToy.h"
#include "GamePlay/TBPickup.h"

void FTBResultPresentation::PrepareGarden(UWorld* World, ATBEscapeExit* Gate)
{
	if (!IsValid(Gate) || GardenStage.IsValid()) return;
	const FVector Origin = Gate->GetActorLocation() + FVector(0, 0, 12000);
	GardenStage = World->SpawnActor<ATBGardenDrive>(Origin, FRotator(0, Gate->GetActorRotation().Yaw, 0));
}

// 決着の理由とステージに合わせて演出を選ぶ。
void FTBResultPresentation::Begin(UWorld* World, ETBResultStyle Style)
{
	auto* State = TB::GS(World);
	if (!State) return;
	Clear(World);
	const auto& Feel = TB::PresentationData().Result;
	State->ResultStartTime = State->GetServerWorldTimeSeconds();
	if (State->Winner == ETBWinner::Toys && State->bVehicleEscapeResult)
	{
		// 車が何台かあるときは、脱出した子が乗っている車を選ぶ。
		for (TActorIterator<ATBEscapeVehicle> It(World); It && !ResultVehicle.IsValid(); ++It)
			for (const ATBCharacter* Toy : It->Passengers)
				if (IsValid(Toy) && State->EscapedInVehicle(Toy->TBPS())) ResultVehicle = *It;
		// 車にいちばん近い出口を、抜けていった出口とみなす。
		float Best = TNumericLimits<float>::Max();
		for (TActorIterator<ATBEscapeExit> It(World); It && ResultVehicle.IsValid(); ++It)
		{
			const float Distance = FVector::DistSquared(It->GetActorLocation(), ResultVehicle->GetActorLocation());
			if (Distance < Best)
			{
				Best = Distance;
				ResultExit = *It;
			}
		}
		if (ResultVehicle.IsValid() && ResultExit.IsValid())
		{
			State->ResultStyle = ETBResultStyle::Car;
			State->ResultShot = ResultExit->ResultCamera->GetComponentTransform();
			State->ResultShot.SetScale3D(FVector::OneVector);
			PrepareGarden(World, ResultExit.Get());
			State->ResultGarden = GardenStage.IsValid() && GardenStage->HasStage() ? GardenStage.Get() : nullptr;
			if (State->ResultGarden)
			{
				State->ResultStyle = ETBResultStyle::GardenDrive;
			}
			ResultVehicle->StartResultDrive(ResultExit->ResultPassPoint(), State->ResultStartTime, Feel.CoverSeconds);
		}
	}
	else if (State->Winner == ETBWinner::Toys && Style == ETBResultStyle::MomArrival)
	{
		// 庭の演出と同じく、試合用の地形や扉から離れた位置に設ける。
		const FVector Origin(0, 0, 24000);
		MomStage = World->SpawnActor<ATBMomStage>(Origin, FRotator::ZeroRotator);
		if (MomStage.IsValid())
		{
			State->ResultStyle = Style;
			State->ResultShot = MomStage->GetActorTransform();
		}
	}
	else if (State->Winner == ETBWinner::Humans && Style == ETBResultStyle::TidyRoom)
	{
		State->ResultStyle = Style;
		const int32 Stage = TBLobbySettings::StageIndex(World);
		State->ResultShot = TB::TidyShot::Room(*State).FloorMark;
		if (Stage == INDEX_NONE)
			for (TActorIterator<ATBCharacter> It(World); It; ++It)
				if (It->IsHuman())
				{
					State->ResultShot.SetLocation(It->GetActorLocation() - FVector(0, 0, It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
					break;
				}
	}
	else if (State->Winner == ETBWinner::Humans && Style == ETBResultStyle::PictureBook)
	{
		State->ResultStyle = Style;
		if (const auto* Room = TB::BookShot::FindRoom(World)) State->ResultShot = Room->FloorPose();
	}
	else if (State->Winner == ETBWinner::Humans)
	{
		FTransform Shot;
		if (const auto* Lid = ATBBoxLid::Find(World); Lid && Lid->ResultShot(Shot))
		{
			State->ResultStyle = ETBResultStyle::Lid;
			State->ResultShot = Shot;
		}
	}
	bResultPlaced = false;
	// 結果の画面を見られる時間は変えず、演出の分だけ延ばす。
	const float TransitionSeconds = State->ResultStyle == ETBResultStyle::None ? 0.f : Feel.CoverSeconds + Feel.RevealSeconds;
	const float IntroSeconds = State->ResultStyle == ETBResultStyle::TidyRoom ? ATBGameState::TidyRoomSeconds :
	    State->ResultStyle == ETBResultStyle::MomArrival ? TB::MomShot::FreeTimeStart :
	    State->ResultGarden ? ATBGardenDrive::FreeTime : TransitionSeconds;
	State->EndTime = State->ResultStartTime +
	    (State->ResultStyle == ETBResultStyle::PictureBook ? ATBGameState::BookSeconds() : IntroSeconds) + DurationSeconds;
	State->ForceNetUpdate();
}

// 演出ごとに決まったタイミングで、勝者と車を自由時間の開始位置に配置する。
void FTBResultPresentation::PlaceWinners(UWorld* World)
{
	auto* State = TB::GS(World);
	if (bResultPlaced || !State) return;
	bResultPlaced = true;
	if (State->ResultStyle == ETBResultStyle::MomArrival && MomStage.IsValid())
	{
		for (TActorIterator<ATBEscapeVehicle> It(World); It; ++It) It->ReleasePassengers();
		MomStage->PlaceToys(*State);
		return;
	}
	const bool bBook = State->ResultStyle == ETBResultStyle::PictureBook;
	if (State->ResultStyle == ETBResultStyle::TidyRoom || bBook)
	{
		for (TActorIterator<ATBEscapeVehicle> It(World); It; ++It) It->ReleasePassengers();
		if (bBook)
		{
			for (TActorIterator<ATBCharacter> It(World); It; ++It)
				if (It->HasCarriedToy()) It->DropToy();
			if (!TB::BookShot::FindRoom(World)) return;
		}
		else
		{
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (!It->IsA<ATBPickup>() && !It->IsA<ATBDummyToy>()) continue;
				if (!It->IsHidden()) { TidyHiddenProps.Add(*It); It->SetActorHiddenInGame(true); }
				if (It->GetActorEnableCollision()) { TidyDisabledProps.Add(*It); It->SetActorEnableCollision(false); }
				It->ForceNetUpdate();
			}
		}
		TArray<ATBCharacter*> Humans;
		for (TActorIterator<ATBCharacter> It(World); It; ++It)
			if (It->TBPS() && It->IsHuman()) Humans.Add(*It);
		Humans.Sort([](const ATBCharacter& A, const ATBCharacter& B) { return A.TBPS()->GetPlayerId() < B.TBPS()->GetPlayerId(); });
		for (int32 Index = 0; Index < Humans.Num(); ++Index)
		{
			ATBCharacter* Human = Humans[Index];
			const int32 Row = Index / 3;
			const float Slot = Index % 3 - .5f * (FMath::Min(3, Humans.Num() - Row * 3) - 1);
			const FVector Offset = bBook ? FVector(72 * Row, 72 * Slot, 0) : FVector(92 * Slot, 24 * Slot + 80 * Row, 0);
			const FVector Feet = State->ResultShot.TransformPosition(Offset);
			const FRotator Face = State->ResultShot.TransformRotation(FRotator(0, bBook ? 180 : -70, 0).Quaternion()).Rotator();
			Human->TeleportTo(Feet + FVector(0, 0, Human->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), Face);
			Human->GetCharacterMovement()->StopMovementImmediately();
			if (AController* Controller = Human->GetController()) Controller->SetControlRotation(Face);
			Human->ForceNetUpdate();
		}
		return;
	}
	PlaceVehicleWinners(World, State);
}

void FTBResultPresentation::PlaceVehicleWinners(UWorld* World, ATBGameState* State)
{
	if (State->ResultGarden)
	{
		if (ResultVehicle.IsValid())
			ResultVehicle->ParkForResults(State->ResultGarden->RoadPose(ATBGardenDrive::ParkTime), false);
		for (TActorIterator<ATBEscapeVehicle> It(World); It; ++It)
			if (*It != ResultVehicle.Get()) It->ReleasePassengers();
		for (TActorIterator<ATBCharacter> It(World); It; ++It)
		{
			if (!State->EscapedInVehicle(It->TBPS()) || It->EscapeVehicle) continue;
			const FTransform Spot = State->ResultGarden->GuestSpot(State->EscapedPlayers.IndexOfByKey(It->TBPS()));
			const FVector Feet = Spot.GetLocation() + FVector(0, 0, It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.);
			It->TeleportTo(Feet, Spot.Rotator());
			if (AController* Controller = It->GetController()) Controller->SetControlRotation(Spot.Rotator());
			It->ForceNetUpdate();
		}
		return;
	}
	if (State->ResultStyle != ETBResultStyle::Car || !ResultVehicle.IsValid() || !ResultExit.IsValid()) return;
	ResultVehicle->ParkForResults(ResultExit->ParkSpot());
	TArray<ATBCharacter*> Escaped;
	for (TActorIterator<ATBCharacter> It(World); It; ++It)
		if (It->TBPS() && State->EscapedInVehicle(It->TBPS())) Escaped.Add(*It);
	Escaped.Sort([](const ATBCharacter& A, const ATBCharacter& B) { return A.TBPS()->GetPlayerId() < B.TBPS()->GetPlayerId(); });
	for (int32 Index = 0; Index < Escaped.Num(); ++Index)
	{
		ATBCharacter* Toy = Escaped[Index];
		const FTransform Spot = ResultExit->LineupSpot(Index, Escaped.Num());
		FVector Location = Spot.GetLocation() + FVector(0, 0, Toy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f);
		const FRotator Facing = Spot.Rotator();
		// 家具などで列の位置にも近くにも立てなければ、車から降りた位置のまま向きだけそろえる。
		if (World->FindTeleportSpot(Toy, Location, Facing))
			Toy->SetActorLocationAndRotation(Location, Facing, false, nullptr, ETeleportType::TeleportPhysics);
		else Toy->SetActorRotation(Facing);
		if (AController* Controller = Toy->GetController()) Controller->SetControlRotation(Facing);
		Toy->GetCharacterMovement()->StopMovementImmediately();
		Toy->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		Toy->ForceNetUpdate();
	}
}

void FTBResultPresentation::DismountGardenPassengers(UWorld* World)
{
	const auto* State = TB::GS(World);
	if (!State || !State->ResultGarden || !ResultVehicle.IsValid()) return;
	State->ResultGarden->DismountPassengers(*State, *ResultVehicle);
}

void FTBResultPresentation::Clear(UWorld* World)
{
	if (MomStage.IsValid()) MomStage->Destroy();
	MomStage.Reset();
	for (const auto& Prop : TidyHiddenProps)
		if (Prop.IsValid()) Prop->SetActorHiddenInGame(false);
	for (const auto& Prop : TidyDisabledProps)
		if (Prop.IsValid()) Prop->SetActorEnableCollision(true);
	TidyHiddenProps.Reset();
	TidyDisabledProps.Reset();
	if (auto* State = TB::GS(World))
	{
		State->ResultStyle = ETBResultStyle::None;
		State->ResultStartTime = 0;
		State->ResultShot = FTransform::Identity;
		State->ResultGarden = nullptr;
	}
	bResultPlaced = true;
	ResultVehicle.Reset();
	ResultExit.Reset();
}


void FTBResultPresentation::DestroyGarden()
{
	if (GardenStage.IsValid()) GardenStage->Destroy();
	GardenStage.Reset();
}
