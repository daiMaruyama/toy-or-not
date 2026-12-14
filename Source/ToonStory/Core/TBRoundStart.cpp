// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBGameMode.h"
#include "TBLobbySettings.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Core/TBController.h"
#include "Core/TBSession.h"
#include "Character/TBCharacter.h"
#include "Character/TBToyCharacter.h"
#include "Character/TBNPCController.h"
#include "Character/TBNPCNavigation.h"
#include "GamePlay/TBBox.h"
#include "GamePlay/TBBoxEscapeCourse.h"
#include "GamePlay/TBHumanEntrance.h"
#include "GamePlay/TBPickup.h"
#include "GamePlay/TBRoundAchievements.h"
#include "GamePlay/Items/TBItemSpawnDirector.h"
#include "Data/TBRuleData.h"
#include "Data/TBDataSettings.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	// Survives GameMode replacement during seamless travel; controllers must not accept the prior round's role.
	uint32 NextPreparationRound = 0;

	// 同じ希望内では抽選し、人間希望・希望なし・おもちゃ希望の順に人間枠を割り当てる。
	TArray<ATBPlayerState*> OrderByTeamPreference(TArray<ATBPlayerState*> Players)
	{
		for (int32 Index = Players.Num() - 1; Index > 0; --Index)
			Players.Swap(Index, FMath::RandRange(0, Index));

		TArray<ATBPlayerState*> Ordered;
		Ordered.Reserve(Players.Num());
		for (ETBTeam Preference : {ETBTeam::Human, ETBTeam::None, ETBTeam::Toy})
		{
			for (auto* Player : Players)
				if (Player->Preference == Preference) Ordered.Add(Player);
		}
		return Ordered;
	}
}

// 一度の試合開始にだけ必要な配置と復元用の記録。試合確定後は巻き戻さない。
class ATBGameMode::FRoundStart
{
public:
	FRoundStart(ATBGameMode& InMode, ATBGameState* InState) : Mode(InMode), MatchInfo(InState) {}

	void Run(ATBController* HostController, const TArray<ATBPlayerState*>& Players, float StageRevealSeconds)
	{
		if (!PrepareStage(HostController)) return;
		if (!CapturePlayers(Players)) return;
		if (!PlacePlayers()) return;
		if (!FinalizeParticipants()) return;
		AssignHumanLooks();
		Commit(StageRevealSeconds);
		NotifyParticipants();
	}

private:
	struct FPlacement
	{
		TWeakObjectPtr<ATBPlayerState> Info;
		TWeakObjectPtr<AController> Controller;
		TWeakObjectPtr<ATBCharacter> Body;
		TWeakObjectPtr<AActor> Start;
		FTransform Original, Destination;
		ETBTeam Team;
		ETBTeam AssignedTeam;
		ETBToyState ToyState;
		bool Frozen;
		int32 Items;
		EMovementMode MovementMode;
		uint8 CustomMode;
		FVector Velocity;
		bool Moved = false;
	};
	TArray<FPlacement> Placements;
	TArray<FPlacement> NPCPlacements;
	ATBGameMode& Mode;
	ATBGameState* MatchInfo;
	int32 OriginalCursor = 0;
	int32 OriginalEntranceCursor = 0;

	static bool ValidParticipant(const FPlacement& Entry)
	{
		return Entry.Info.IsValid() && Entry.Controller.IsValid() && Entry.Body.IsValid() &&
		       Entry.Info->GetPawn() == Entry.Body.Get() && Entry.Body->GetController() == Entry.Controller.Get() &&
		       Entry.Controller->GetPlayerState<ATBPlayerState>() == Entry.Info.Get();
	}

	bool PrepareStage(ATBController* HostController);
	bool CapturePlayers(const TArray<ATBPlayerState*>& Players);
	bool PlacePlayers();
	bool FinalizeParticipants();
	void Rollback(const FString& Reason);
	void AssignHumanLooks();
	void Commit(float StageRevealSeconds);
	void NotifyParticipants();
};

void ATBGameMode::PrepareRound(ATBGameState* MatchInfo, ATBController* HostController,
                               const TArray<ATBPlayerState*>& Players, float StageRevealSeconds)
{
	FRoundStart(*this, MatchInfo).Run(HostController, Players, StageRevealSeconds);
}

bool ATBGameMode::FRoundStart::PrepareStage(ATBController* HostController)
{
	int32 Items = 0, Boxes = 0;
	for (TActorIterator<ATBPickup> It(Mode.GetWorld()); It; ++It)
	{
		if (!It->bTaken)
		{
			++Items;
		}
	}
	for (TActorIterator<ATBBox> It(Mode.GetWorld()); It; ++It)
	{
		MatchInfo->Box = *It;
		++Boxes;
	}
	if (Boxes != 1 || Items < MatchInfo->Settings.RequiredItems)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ToyBoxMatch] Start refused on %s: boxes %d, items %d/%d"),
		       *Mode.GetWorld()->GetMapName(), Boxes, Items, MatchInfo->Settings.RequiredItems);
		if (HostController)
		{
			HostController->ClientNotice(
			    FString::Printf(TEXT("Map requires exactly one box and enough items (boxes %d, items %d/%d)."), Boxes,
			                    Items, MatchInfo->Settings.RequiredItems));
		}
		return false;
	}
	if ((MatchInfo->Settings.NPCHumans > 0 || MatchInfo->Settings.NPCToys > 0) &&
	    !TBNPCNavigation::Prepare(Mode.GetWorld()))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ToyBoxMatch] Start refused map=%s reason=NPC navigation npcHuman=%d npcToy=%d"),
		    *Mode.GetWorld()->GetMapName(), MatchInfo->Settings.NPCHumans, MatchInfo->Settings.NPCToys);
		if (HostController) HostController->ClientNotice(TEXT("NPCの移動経路を準備できませんでした。"));
		return false;
	}
	Mode.RoundEntrance = ATBHumanEntrance::Find(Mode.GetWorld());
	Mode.EntranceCursor = 0;
	FString SetupError;
	if ((TBLobbySettings::StageIndex(Mode.GetWorld()) == TBLobbySettings::HouseStageId && !Mode.RoundEntrance.IsValid()) ||
	    (Mode.RoundEntrance.IsValid() && !Mode.RoundEntrance->ValidateGroup(Mode.GameSession ? Mode.GameSession->MaxPlayers : 8, SetupError)))
	{
		Mode.FailRoundStart(SetupError.IsEmpty() ? TEXT("ステージの入口設定が不足または重複しています。") : SetupError, true);
		return false;
	}
	int32 Courses = 0;
	for (TActorIterator<ATBBoxEscapeCourse> It(Mode.GetWorld()); It; ++It)
	{
		if (++Courses > 1) { Mode.FailRoundStart(TEXT("脱出コースを一つだけ登録してください。"), true); return false; }
		if (It->Box != MatchInfo->Box || !It->Validate(SetupError))
		{ Mode.FailRoundStart(SetupError.IsEmpty() ? TEXT("脱出コースの箱参照が違います。") : SetupError, true); return false; }
	}
	return true;
}

bool ATBGameMode::FRoundStart::CapturePlayers(const TArray<ATBPlayerState*>& Players)
{
	const auto Ordered = OrderByTeamPreference(Players);
	OriginalCursor = Mode.SpawnCursor;
	OriginalEntranceCursor = Mode.EntranceCursor;
	if (Ordered.Num() != Players.Num() || TActorIterator<ATBNPCController>(Mode.GetWorld()))
	{
		Mode.FailRoundStart(TEXT("参加者またはNPCの開始状態を確認できませんでした。"), true);
		return false;
	}
	for (auto* Info : Ordered)
	{
		auto* Body = IsValid(Info) ? Cast<ATBCharacter>(Info->GetPawn()) : nullptr;
		auto* Controller = Body ? Body->GetController() : nullptr;
		if (!IsValid(Body) || !IsValid(Controller) || Controller->GetPlayerState<ATBPlayerState>() != Info)
		{
			Mode.FailRoundStart(TEXT("参加者のキャラクターを確認できませんでした。"), true);
			return false;
		}
		const auto* Movement = Body->GetCharacterMovement();
		FPlacement Entry;
		Entry.Info = Info; Entry.Controller = Controller; Entry.Body = Body;
		Entry.Original = Body->GetActorTransform();
		Entry.Team = Info->Team; Entry.ToyState = Info->ToyState; Entry.Frozen = Info->bFrozen; Entry.Items = Info->Items;
		Entry.AssignedTeam = Placements.Num() < MatchInfo->Settings.Humans ? ETBTeam::Human : ETBTeam::Toy;
		Entry.MovementMode = Movement->MovementMode; Entry.CustomMode = Movement->CustomMovementMode;
		Entry.Velocity = Movement->Velocity;
		Placements.Add(Entry);
	}
	return true;
}

void ATBGameMode::FRoundStart::Rollback(const FString& Reason)
{
	if (Mode.RoundEntrance.IsValid()) Mode.RoundEntrance->SetPreparing(false);
	bool Recovered = true;
	// Restore every role before restoring any collision shape or position.
	for (const auto& Entry : Placements)
	{
		if (!Entry.Info.IsValid()) { Recovered = false; continue; }
		Entry.Info->Team = Entry.Team; Entry.Info->ToyState = Entry.ToyState;
		Entry.Info->bFrozen = Entry.Frozen; Entry.Info->Items = Entry.Items;
	}
	for (const auto& Entry : Placements)
	{
		if (!ValidParticipant(Entry)) { Recovered = false; continue; }
		Entry.Body->ApplyState();
	}
	for (int32 Index = Placements.Num() - 1; Index >= 0; --Index)
	{
		const auto& Entry = Placements[Index];
		if (!ValidParticipant(Entry)) { Recovered = false; continue; }
		if (Entry.Moved)
		{
			bool Restored = false;
#if WITH_DEV_AUTOMATION_TESTS
			if (!Mode.bTestFailRollback)
#endif
			Restored = Entry.Body->TeleportTo(Entry.Original.GetLocation(), Entry.Original.Rotator());
			// Collision adjustment is acceptable only within one centimetre of the saved position.
			if (!Restored || !ValidParticipant(Entry) || !Entry.Body->GetActorLocation().Equals(Entry.Original.GetLocation(), 1.f) ||
			    !Entry.Body->GetActorRotation().Equals(Entry.Original.Rotator(), .1f)) Recovered = false;
		}
		if (!ValidParticipant(Entry)) { Recovered = false; continue; }
		auto* Movement = Entry.Body->GetCharacterMovement();
		Movement->SetMovementMode(Entry.MovementMode, Entry.CustomMode);
		if (!ValidParticipant(Entry)) { Recovered = false; continue; }
		Movement->Velocity = Entry.Velocity;
		Entry.Body->ForceNetUpdate();
	}
	Mode.SpawnCursor = OriginalCursor;
	Mode.EntranceCursor = OriginalEntranceCursor;
	Mode.FailRoundStart(Reason, Recovered);
}

bool ATBGameMode::FRoundStart::PlacePlayers()
{
	Mode.PreparationViewAttempt = ++NextPreparationRound;
	if (Mode.PreparationViewAttempt == 0) Mode.PreparationViewAttempt = ++NextPreparationRound;
	if (Mode.RoundEntrance.IsValid()) Mode.RoundEntrance->SetPreparing(true);
	for (const auto& Entry : Placements)
		if (auto* PC = Cast<ATBController>(Entry.Controller.Get())) PC->ClientPreparationBegin(Mode.PreparationViewAttempt);
	for (int32 Index = 0; Index < Placements.Num(); ++Index)
	{
		const auto& Entry = Placements[Index];
		if (!ValidParticipant(Entry)) { Rollback(TEXT("開始準備中に参加者が変わりました。")); return false; }
		auto* ToyPlayerInfo = Entry.Info.Get();
		ToyPlayerInfo->Team = Entry.AssignedTeam;
		ToyPlayerInfo->ToyState = ETBToyState::Free;
		ToyPlayerInfo->bFrozen = false;
		ToyPlayerInfo->SetGaze(ETBGazeState::None);
		ToyPlayerInfo->Items = 0;
		Entry.Body->ApplyState();
	}
	// Choose once, after final roles/body sizes are applied, before moving anybody.
	for (auto& Entry : Placements)
	{
		if (!ValidParticipant(Entry)) { Rollback(TEXT("開始準備中に参加者が変わりました。")); return false; }
		auto* Start = Mode.ChoosePlayerStart(Entry.Controller.Get());
		if (!IsValid(Start)) { Rollback(TEXT("開始位置がありません。ステージの配置を確認してください。")); return false; }
		Entry.Start = Start;
		Entry.Destination = Start->GetActorTransform();
	}
	for (auto& Entry : Placements)
	{
		if (!ValidParticipant(Entry) || !Entry.Start.IsValid())
		{ Rollback(TEXT("開始配置中に参加者または開始位置が変わりました。")); return false; }
		if (Mode.RoundEntrance.IsValid() && Entry.Info->Team == ETBTeam::Human)
		{
			FCollisionQueryParams Query(SCENE_QUERY_STAT(TBFinalEntranceBody), false, Entry.Body.Get());
			for (const auto& Participant : Placements) if (Participant.Body.IsValid()) Query.AddIgnoredActor(Participant.Body.Get());
			const auto* Capsule = Entry.Body->GetCapsuleComponent();
			if (!TB::SupportsCapsule(Mode.GetWorld(), Entry.Destination.GetLocation(),
			    Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight(), ECC_Pawn, Query,
			    Entry.Body->GetCharacterMovement()->GetWalkableFloorZ()))
			{ Rollback(TEXT("最終体格で入口の安全な床・頭上空間を確認できませんでした。")); return false; }
		}
		const bool Placed = Entry.Body->TeleportTo(Entry.Destination.GetLocation(), Entry.Destination.Rotator());
		Entry.Moved = Placed || (Entry.Body.IsValid() && !Entry.Body->GetActorTransform().Equals(Entry.Original));
		if (!Placed || !ValidParticipant(Entry))
		{ Rollback(TEXT("開始位置が塞がれています。ステージの配置を確認してください。")); return false; }
		// TeleportTo can succeed at a collision-adjusted location. Validate the actual arrival.
		if (!Entry.Body->GetActorLocation().Equals(Entry.Destination.GetLocation(), 1.f))
		{
			UE_LOG(LogTemp, Warning, TEXT("[ToyBoxMatch] Start placement adjusted map=%s team=%d requested=%s actual=%s radius=%.3f half=%.3f"),
			    *Mode.GetWorld()->GetMapName(), int32(Entry.AssignedTeam), *Entry.Destination.GetLocation().ToString(),
			    *Entry.Body->GetActorLocation().ToString(), Entry.Body->GetCapsuleComponent()->GetScaledCapsuleRadius(),
			    Entry.Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			Rollback(TEXT("開始位置から外れて配置されました。ステージの配置を確認してください。")); return false;
		}
		if (Mode.RoundEntrance.IsValid() && Entry.Info->Team == ETBTeam::Human)
		{
			FCollisionQueryParams Query(SCENE_QUERY_STAT(TBArrivedEntranceBody), false, Entry.Body.Get());
			const auto* Capsule = Entry.Body->GetCapsuleComponent();
			if (!TB::SupportsCapsule(Mode.GetWorld(), Entry.Body->GetActorLocation(),
			    Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight(), ECC_Pawn, Query,
			    Entry.Body->GetCharacterMovement()->GetWalkableFloorZ()))
			{ Rollback(TEXT("入口への配置後に安全な床・空間を確認できませんでした。")); return false; }
		}
	}
	if (Mode.LobbyPlayerCount() != Placements.Num())
	{ Rollback(TEXT("開始準備中に参加人数が変わりました。")); return false; }
	return true;
}

bool ATBGameMode::FRoundStart::FinalizeParticipants()
{
	// Spawn only after travel and player assignment; NPCs are not network arrivals or ready voters.
	if (!Mode.SpawnNPCs())
	{
		Mode.RemoveNPCs();
		Rollback(TEXT("NPCを配置できませんでした。"));
		return false;
	}
	for (const auto& Entry : Placements)
	{
		if (!ValidParticipant(Entry))
		{ Mode.RemoveNPCs(); Rollback(TEXT("開始確定前に参加者が変わりました。")); return false; }
	}
	for (const auto& Entry : Placements)
	{
		if (auto* Toy = Cast<ATBToyCharacter>(Entry.Body.Get())) Toy->ChooseRandomToy();
		if (!ValidParticipant(Entry))
		{ Mode.RemoveNPCs(); Rollback(TEXT("開始確定中に参加者が変わりました。")); return false; }
		Entry.Body->ClearHeldInteraction();
		Entry.Info->OnRep_State();
		if (!ValidParticipant(Entry))
		{ Mode.RemoveNPCs(); Rollback(TEXT("開始確定中に参加者が変わりました。")); return false; }
	}
	for (const auto& Entry : Placements)
	{
		if (!ValidParticipant(Entry))
		{ Mode.RemoveNPCs(); Rollback(TEXT("開始確定中に参加者が変わりました。")); return false; }
		Entry.Info->ForceNetUpdate();
		Entry.Body->ForceNetUpdate();
	}
	if (Mode.LobbyPlayerCount() != Placements.Num())
	{ Mode.RemoveNPCs(); Rollback(TEXT("開始確定中に参加人数が変わりました。")); return false; }
	for (TActorIterator<ATBNPCController> It(Mode.GetWorld()); It; ++It)
	{
		FPlacement Entry{};
		Entry.Controller = *It;
		Entry.Info = It->GetPlayerState<ATBPlayerState>();
		Entry.Body = Cast<ATBCharacter>(It->GetPawn());
		if (!ValidParticipant(Entry))
		{ Mode.RemoveNPCs(); Rollback(TEXT("開始確定前にNPCが変わりました。")); return false; }
		Entry.AssignedTeam = Entry.Info->Team;
		NPCPlacements.Add(Entry);
	}
	return true;
}

void ATBGameMode::FRoundStart::AssignHumanLooks()
{
	TArray<TSoftClassPtr<AActor>> HumanLooks;
	for (const auto& Look : GetDefault<UTBDataSettings>()->HumanAppearances)
		if (!Look.IsNull()) HumanLooks.AddUnique(Look);
	TArray<TSoftClassPtr<AActor>> RemainingLooks;
	auto DrawLooks = [&HumanLooks, &RemainingLooks](const TArray<FPlacement>& Participants)
	{
		for (const auto& Entry : Participants)
		{
			auto& Look = Entry.Info->HumanAppearance;
			Look.Reset();
			if (Entry.AssignedTeam != ETBTeam::Human || HumanLooks.IsEmpty()) continue;
			if (RemainingLooks.IsEmpty()) RemainingLooks = HumanLooks;
			const int32 Index = FMath::RandHelper(RemainingLooks.Num());
			Look = RemainingLooks[Index];
			RemainingLooks.RemoveAtSwap(Index);
		}
	};
	DrawLooks(Placements);
	DrawLooks(NPCPlacements);
}

void ATBGameMode::FRoundStart::Commit(float StageRevealSeconds)
{
	MatchInfo->Collected = 0;
	MatchInfo->bEscapePhase = false;
	MatchInfo->Ignition = {};
	MatchInfo->bVehicleEscapeResult = false;
	MatchInfo->EscapedPlayers.Reset();
	Mode.Results.Clear(Mode.GetWorld());
	MatchInfo->BoxedCount = 0;
	MatchInfo->Winner = ETBWinner::None;
	MatchInfo->Reason.Reset();
	MatchInfo->HidePreparation.bValid = true;
	MatchInfo->HidePreparation.bHiding = true;
	Mode.PreparationRound = Mode.PreparationViewAttempt;
	Mode.RoundAchievements->BeginRound();
	MatchInfo->HidePreparation.Round = Mode.PreparationRound;
	MatchInfo->HidePreparation.StartsAt = MatchInfo->GetServerWorldTimeSeconds() + StageRevealSeconds;
	MatchInfo->HidePreparation.EndsAt = MatchInfo->HidePreparation.StartsAt + TB::Rules().Match.HidePreparationSeconds;
	MatchInfo->EndTime = 0;
	MatchInfo->Phase = ETBPhase::Playing;
}

void ATBGameMode::FRoundStart::NotifyParticipants()
{
	const uint32 CommittedRound = Mode.PreparationRound;
	const auto CommittedEntrance = Mode.RoundEntrance;
	auto CheckCommittedParticipants = [&]()
	{
		// A callback may already have ended this round. Never send its old rotation/role afterward.
		if (!IsValid(MatchInfo) || TB::GS(Mode.GetWorld()) != MatchInfo || MatchInfo->Phase != ETBPhase::Playing ||
		    Mode.PreparationRound != CommittedRound || !MatchInfo->HidePreparation.bValid ||
		    !MatchInfo->HidePreparation.bHiding || MatchInfo->HidePreparation.Round != CommittedRound)
		{
			UE_LOG(LogTemp, Warning, TEXT("[ToyBoxMatch] Start notification stopped map=%s reason=commit context changed expectedRound=%u"),
			    *Mode.GetWorld()->GetMapName(), CommittedRound);
			return false;
		}
		bool Valid = Mode.LobbyPlayerCount() == Placements.Num() &&
		    MatchInfo->PlayerArray.Num() == Placements.Num() + NPCPlacements.Num() &&
		    (!CommittedEntrance.IsExplicitlyNull() ? CommittedEntrance.IsValid() && Mode.RoundEntrance == CommittedEntrance : !Mode.RoundEntrance.IsValid());
		for (const auto& Entry : Placements)
			Valid &= ValidParticipant(Entry) && Entry.Info->Team == Entry.AssignedTeam;
		for (const auto& Entry : NPCPlacements)
			Valid &= ValidParticipant(Entry) && Entry.Info->Team == Entry.AssignedTeam;
		if (!Valid)
		{
			UE_LOG(LogTemp, Warning, TEXT("[ToyBoxMatch] Start aborted map=%s reason=committed participants changed players=%d expected=%d"),
			    *Mode.GetWorld()->GetMapName(), MatchInfo->PlayerArray.Num(), Placements.Num() + NPCPlacements.Num());
			Mode.Finish(ETBWinner::None, TEXT("開始確定後に参加者が変わりました。ロビーへ戻ってください。"), true);
		}
		return Valid;
	};
	for (const auto& Entry : NPCPlacements)
	{
		if (!CheckCommittedParticipants()) return;
		Entry.Body->ApplyState();
		if (!CheckCommittedParticipants()) return;
	}
	for (const auto& Entry : Placements)
	{
		if (!CheckCommittedParticipants()) return;
		Entry.Body->ApplyState();
		if (!CheckCommittedParticipants()) return;
	}
	// All placement and state callbacks succeeded before any entrance view is changed.
	for (const auto& Entry : Placements)
	{
		if (!CheckCommittedParticipants()) return;
		if (auto* PC = Cast<ATBController>(Entry.Controller.Get()))
		{
			if ((CommittedEntrance.IsValid() && Entry.AssignedTeam == ETBTeam::Human) ||
			    (Entry.Start.IsValid() && Entry.Start->ActorHasTag(TEXT("TBMatchStart"))))
			{
				const FRotator Facing(0, Entry.Destination.Rotator().Yaw, 0);
				PC->SetControlRotation(Facing);
				if (!CheckCommittedParticipants()) return;
				PC->ClientSetRotation(Facing, true);
				if (!CheckCommittedParticipants()) return;
			}
			PC->ClientPreparationRole(CommittedRound, Entry.AssignedTeam);
			if (!CheckCommittedParticipants()) return;
		}
	}
	Mode.ItemSpawns->StartRound();
	MatchInfo->ForceNetUpdate();
	if (auto* Session = Mode.GetGameInstance()->GetSubsystem<UTBSession>())
	{
		Session->RefreshLobbyAvailability();
	}
}
