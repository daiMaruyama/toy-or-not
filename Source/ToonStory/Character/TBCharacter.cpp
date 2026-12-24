// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBCharacter.h"
#include "GamePlay/Items/TBGardenDrive.h"
#include "TBHumanPose.h"
#include "TBToyCharacter.h"
#include "TBToyCarVisual.h"
#include "TBToyPresentation.h"
#include "GamePlay/TBRoomLighting.h"
#include "GamePlay/TBRoundAchievements.h"
#include "Audio/TBAudioEvents.h"
#include "Core/TBPlayerState.h"
#include "Core/TBGameState.h"
#include "Data/TBCinematicShots.h"
#include "Core/TBGameMode.h"
#include "Core/TBController.h"
#include "Core/TBGameUserSettings.h"
#include "Input/TBInputSettings.h"
#include "Input/TBKeyLabels.h"
#include "Input/TBKeyRemap.h"
#include "UI/TBHUD.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "Character/TBMovement.h"
#include "Character/TBVoiceComponent.h"
#include "Audio/TBCharacterAudioComponent.h"
#include "GamePlay/TBBox.h"
#include "GamePlay/TBDummyToy.h"
#include "GamePlay/TBPickup.h"
#include "GamePlay/Items/TBInteractionTarget.h"
#include "GamePlay/Items/TBCarryableItem.h"
#include "GamePlay/Items/TBWalkieTalkie.h"
#include "GamePlay/Items/TBEscapeVehicle.h"
#include "Data/TBEscapeVehicleData.h"
#include "GamePlay/TBRuleMath.h"
#include "Data/TBCharacterData.h"
#include "Data/TBRuleData.h"
#include "Core/TBGameHelpers.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimInstance.h"
#include "Components/InputComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/SpringArmComponent.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ATBCharacter::ATBCharacter(const FObjectInitializer& Init)
    : Super(Init.SetDefaultSubobjectClass<UTBMovement>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(30);
	SetMinNetUpdateFrequency(15);
	GetCapsuleComponent()->InitCapsuleSize(26, 65);
	HumanVisual = CreateDefaultSubobject<UChildActorComponent>(TEXT("HumanVisual"));
	HumanVisual->SetupAttachment(GetMesh());
	GetCapsuleComponent()->SetGenerateOverlapEvents(true);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	// 運搬カメラの壁よけ判定で、人間自身に当たってアームが縮まないようにする。
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	InitializeComfortMovement();
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetRootComponent());
	Camera->bUsePawnControlRotation = true;
	Camera->SetRelativeLocation(FVector(0, 0, 64));
	CarryCameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("CarryCameraArm"));
	CarryCameraArm->SetupAttachment(GetRootComponent());
	// 位置は人間に追従し、回転は所有者であるおもちゃの視点を使う。
	CarryCameraArm->SetUsingAbsoluteRotation(true);
	CarryCameraArm->SetUsingAbsoluteScale(true);
	CarryCameraArm->bUsePawnControlRotation = true;
	// 人間のメッシュ側のネット補間を使い、注視点だけが遅れて中心からずれるのを防ぐ。
	CarryCameraArm->bEnableCameraLag = false;
	CarryCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("CarryCamera"));
	CarryCamera->SetupAttachment(CarryCameraArm, USpringArmComponent::SocketName);
	CarryCamera->SetAutoActivate(false);
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	// 表示する身体も運搬カメラと同じ補間に追従させる。
	Body->SetupAttachment(GetMesh());
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetOwnerNoSee(true);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Body->SetStaticMesh(Cube.Object);
	}
	Body->SetRelativeScale3D(FVector(.55, .55, 1.6));
	// 最初の箱の時は非表示に。
	Body->SetVisibility(false);
	CarryAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("CarryAnchor"));
	// ルートはネット更新で飛び飛びに動くので、補間されるメッシュに付ける。
	CarryAnchor->SetupAttachment(GetMesh());
	CarryAnchor->SetUsingAbsoluteScale(true);
	CarryAnchor->SetUsingAbsoluteRotation(true);
	CarryAnchor->SetRelativeLocation(FVector(95, 0, 10));
	Voice = CreateDefaultSubobject<UTBVoiceComponent>(TEXT("Voice"));
	CreateDefaultSubobject<UTBCharacterAudioComponent>(TEXT("GameplayAudio"));
}

void ATBCharacter::BeginPlay()
{
	Super::BeginPlay();
	LoadedChildMesh = ChildMesh.LoadSynchronous();
	LoadedChildAnimation = ChildAnimation.LoadSynchronous();
	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// 視界判定と同じ視野角・基準の画面比で映す。運ばれている間も同じにして、切り替えのたびに視野角が伸び縮みしないようにする。
	// 縦の視野は基準の画面比で決まり、狭い画面では横だけ狭く映る（判定も同じ範囲）。
	const auto& Vision = TB::Rules().Vision;
	Camera->FieldOfView = Vision.FieldOfView;
	Camera->AspectRatio = Vision.AspectRatio();
	CarryCamera->FieldOfView = Camera->FieldOfView;
	CarryCamera->AspectRatio = Camera->AspectRatio;
	const auto& CarryView = TB::CharacterData().CarryCamera;
	CarryCameraArm->TargetArmLength = CarryView.ArmLength;
	CarryCameraArm->TargetOffset = FVector(0, 0, CarryView.LookHeight);
	bAppearanceInitialized = false;
	// PlayerState が届くまで ApplyState は何もしないので、その間もエンジンの初期値ではなく人間の速さで動かす。
	ApplyComfortMovement(false);
	ApplyState();
	if (auto* GameMode = GetWorld()->GetAuthGameMode<ATBGameMode>())
	{
		AddTickPrerequisiteActor(GameMode);
	}
}

void ATBCharacter::UpdateAppearance(bool bToy)
{
	if (bAppearanceInitialized && bShowingToy == bToy)
	{
		return;
	}
	// Possession can apply appearance before BeginPlay; retain assets on that path too.
	if (!bToy)
	{
		if (!LoadedChildMesh) LoadedChildMesh = ChildMesh.LoadSynchronous();
		if (!LoadedChildAnimation) LoadedChildAnimation = ChildAnimation.LoadSynchronous();
	}
	bAppearanceInitialized = true;
	bShowingToy = bToy;
	GetMesh()->SetVisibility(false);
	Body->SetVisibility(true);
	if (!bToy && LoadedChildMesh)
	{
		Body->SetVisibility(false);
		auto* Visual = GetMesh();
		Visual->SetSkeletalMesh(LoadedChildMesh);
		const FBoxSphereBounds Bounds = LoadedChildMesh->GetBounds();
		const float Scale = 125.f / FMath::Max(1.f, float(Bounds.BoxExtent.Z * 2));
		Visual->SetRelativeScale3D(FVector(Scale));
		// 速度の切り替えはABPに任せ、待機も含めた一律の早回しを避ける。
		Visual->GlobalAnimRateScale = 1.f;
		const float FloorClearance =
		    (UCharacterMovementComponent::MIN_FLOOR_DIST + UCharacterMovementComponent::MAX_FLOOR_DIST) * .5f;
		const float MeshBottom = (Bounds.Origin.Z - Bounds.BoxExtent.Z) * Scale;
		Visual->SetRelativeLocation(FVector(0, 0, -65 - FloorClearance - MeshBottom));
		// リターゲット後の子どもの姿勢はメッシュの+Yが正面。Pawnの+X（視点のYaw）へ合わせる。
		Visual->SetRelativeRotation(FRotator(0, -90, 0));
		// 他プレイヤー側の移動補間は記録済みのメッシュ位置へ毎フレーム戻すため、記録も更新しないと足が浮く。
		StandingMeshOffset = Visual->GetRelativeLocation();
		CacheInitialMeshOffset(StandingMeshOffset, Visual->GetRelativeRotation());
		if (LoadedChildAnimation)
		{
			Visual->SetAnimInstanceClass(LoadedChildAnimation);
			Visual->SetOverridePostProcessAnimBP(LoadClass<UAnimInstance>(nullptr, HumanPosePath));
		}
		Visual->SetVisibility(true);
	}
	else
	{
		Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Body->SetRelativeLocation(FVector::ZeroVector);
		Body->SetRelativeScale3D(bToy ? FVector(.18, .18, .25) : FVector(.45, .45, 1.2));
	}
	// メッシュの縮尺・正面補正に影響されず、従来のPawn基準の運搬位置を保つ。
	const FTransform MeshTransform = GetMesh()->GetRelativeTransform();
	CarryAnchor->SetRelativeLocation(MeshTransform.InverseTransformPosition(FVector(95, 0, 10)));
	CarryAnchor->SetRelativeRotation(MeshTransform.GetRotation().Inverse());
	if (!bToy && GetMesh()->DoesSocketExist(TEXT("hand_r")))
	{
		CarryAnchor->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		                               TEXT("hand_r"));
		CarryAnchor->SetRelativeLocation(FVector::ZeroVector);
		GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}
}

ATBPlayerState* ATBCharacter::TBPS() const
{
	return GetPlayerState<ATBPlayerState>();
}

bool ATBCharacter::IsHuman() const
{
	return TBPS() && TBPS()->Team == ETBTeam::Human;
}

bool ATBCharacter::GetHumanLook(FTBHumanLookSnapshot& Out) const
{
	Out = FTBHumanLookSnapshot();
	const auto* State = TB::GS(GetWorld());
	auto* Player = TBPS();
	const double ServerNow = State ? State->GetServerWorldTimeSeconds() : 0;
	if (!IsValid(Player) || Player->Team != ETBTeam::Human || !State || State->Phase != ETBPhase::Playing ||
	    State->IsPreparing() || !FMath::IsFinite(ServerNow) || !FMath::IsFinite(State->EndTime) ||
	    State->EndTime <= 0 || State->EndTime <= ServerNow) return false;
	const auto* OwnerController = GetController();
	if (HasAuthority())
	{
		if (!IsValid(OwnerController) || OwnerController->GetPawn() != this ||
		    OwnerController->GetPlayerState<ATBPlayerState>() != Player || HumanLookPossession == 0) return false;
		Out.bValid = true; Out.Player = Player; Out.Round = State->HidePreparation.Round; Out.Possession = HumanLookPossession;
		Out.View = OwnerController->GetControlRotation();
	}
	else
	{
		if (bHumanLookRejected || !HumanLook.bValid || !IsValid(HumanLook.Player) || HumanLook.Player != Player ||
		    HumanLook.Possession != ObservedHumanLookPossession ||
		    HumanLook.Round != State->HidePreparation.Round || HumanLook.Possession == 0) return false;
		Out = HumanLook;
		if (IsLocallyControlled())
		{
			if (!IsValid(OwnerController) || OwnerController->GetPawn() != this ||
			    OwnerController->GetPlayerState<ATBPlayerState>() != Player) { Out = FTBHumanLookSnapshot(); return false; }
			Out.View = OwnerController->GetControlRotation();
		}
	}
	if (Out.View.ContainsNaN()) { Out = FTBHumanLookSnapshot(); return false; }
	Out.View = FRotator(FRotator::NormalizeAxis(Out.View.Pitch), FRotator::NormalizeAxis(Out.View.Yaw), 0);
	return true;
}

void ATBCharacter::UpdateHumanLook()
{
	if (!HasAuthority()) return;
	FTBHumanLookSnapshot Next;
	GetHumanLook(Next);
	if (HumanLook.bValid && (!Next.bValid || HumanLook.Player != Next.Player || HumanLook.Round != Next.Round))
		InvalidateHumanLook();
	// A normal replicated property at the existing actor update frequency; no per-frame RPC.
	Next.Possession = HumanLookPossession;
	HumanLook = Next;
}

void ATBCharacter::OnRep_HumanLook()
{
	const uint32 Incoming = HumanLook.Possession;
	// Serial comparison also handles wrap-around. An old generation cannot revive an invalidated pose.
	bHumanLookRejected = Incoming == 0 || (ObservedHumanLookPossession != 0 && Incoming != ObservedHumanLookPossession &&
	    uint32(Incoming - ObservedHumanLookPossession) > uint32(MAX_int32));
	if (!bHumanLookRejected) ObservedHumanLookPossession = Incoming;
}

void ATBCharacter::InvalidateHumanLook()
{
	if (!HasAuthority()) return;
	CancelEmote();
	if (++HumanLookPossession == 0) ++HumanLookPossession;
	HumanLook = FTBHumanLookSnapshot();
	HumanLook.Possession = HumanLookPossession;
	ForceNetUpdate();
}

double ATBCharacter::EmoteDuration(ETBEmoteKind Kind)
{
	return FTBCharacterEmotes::EmoteDuration(Kind);
}

bool ATBCharacter::SupportsEmotes() const
{
	return Emotes.SupportsEmotes();
}

bool ATBCharacter::EmoteGameplayEligible() const
{
	return Emotes.EmoteGameplayEligible();
}

bool ATBCharacter::EmoteEligible() const
{
	return Emotes.EmoteEligible();
}

bool ATBCharacter::CanRequestEmote() const
{
	return Emotes.CanRequestEmote();
}

bool ATBCharacter::RequestEmote(ETBEmoteKind Kind)
{
	if (!SupportsEmoteKind(Kind) || !CanRequestEmote()) return false;
	if (Emote.bActive && Emote.Kind == Kind && TB::GS(GetWorld())->GetServerWorldTimeSeconds() < Emote.EndsAt) return false;
	if (HasAuthority()) return TryEmote(Kind);
	ServerEmote(Kind, Emote.Round, Emote.Possession);
	return true; // Request delivery is not a claim of server acceptance.
}

bool ATBCharacter::SupportsEmoteKind(ETBEmoteKind Kind) const
{
	return Emotes.SupportsEmoteKind(Kind);
}

void ATBCharacter::ServerEmote_Implementation(ETBEmoteKind Kind, uint32 ExpectedRound, uint32 ExpectedPossession)
{
	const auto* State = TB::GS(GetWorld());
	if (!State || ExpectedRound != State->HidePreparation.Round || ExpectedPossession != HumanLookPossession || !TryEmote(Kind))
		if (auto* PC = Cast<ATBController>(GetController())) PC->ClientNotice(TEXT("今はエモートできません。安全な場所で止まってから選んでください。"));
}

bool ATBCharacter::TryEmote(ETBEmoteKind Kind)
{
	return Emotes.TryEmote(Kind);
}

void ATBCharacter::CancelEmote(bool bInterrupted)
{
	Emotes.CancelEmote(bInterrupted);
}

void ATBCharacter::UpdateEmote()
{
	Emotes.UpdateEmote();
}

void ATBCharacter::OnRep_Emote()
{
	Emotes.OnRep_Emote();
}

bool ATBCharacter::GetEmoteSample(FTBEmoteSample& Out) const
{
	return Emotes.GetEmoteSample(Out);
}

void ATBCharacter::RestoreEmoteHair()
{
	Emotes.RestoreEmoteHair();
}

void ATBCharacter::UpdateHairEmote()
{
	Emotes.UpdateHairEmote();
}

void ATBCharacter::OnEmoteVisualEndPlay(AActor* Visual, EEndPlayReason::Type Reason)
{
	TBToyPresentation::RestoreEmoteVisual(Visual);
}

void ATBCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason == EEndPlayReason::Destroyed && HasAuthority() && IsValid(CarriedItem))
	{
		CarriedItem->ReturnToPlacement();
	}
	CancelEmote();
	RestoreEmoteHair();
	TBToyPresentation::RestoreEmoteOwner(this);
	Super::EndPlay(EndPlayReason);
}

bool ATBCharacter::CanAct(bool bAllowBoxed) const
{
	const auto* ToyPlayerInfo = TBPS();
	const auto* State = TB::GS(GetWorld());
	return TB::Playing(GetWorld()) && State && !State->IsPreparing() && !State->IsIgniting() && ToyPlayerInfo && !ToyPlayerInfo->bFrozen &&
	       (ToyPlayerInfo->Team == ETBTeam::Human ||
	        (ToyPlayerInfo->Team == ETBTeam::Toy && (ToyPlayerInfo->ToyState == ETBToyState::Free ||
	         (bAllowBoxed && ToyPlayerInfo->ToyState == ETBToyState::Boxed))));
}

bool ATBCharacter::IsCelebrating() const
{
	const auto* State = TB::GS(GetWorld());
	const auto* Info = TBPS();
	if (State && (State->ResultStyle == ETBResultStyle::GardenDrive || State->ResultStyle == ETBResultStyle::MomArrival ||
	    State->ResultStyle == ETBResultStyle::PictureBook || State->ResultStyle == ETBResultStyle::TidyRoom) && !State->IsResultRevealed()) return false;
	return State && State->DidPlayerWin(Info);
}

bool ATBCharacter::IsGazeFrozen() const
{
	return !IsCelebrating() && TBPS() && TBPS()->bFrozen;
}

bool ATBCharacter::IsSeen() const
{
	return !IsGazeFrozen() && TBPS() && TBPS()->GazeState == ETBGazeState::Seen;
}

bool ATBCharacter::IsGazed() const
{
	return !IsGazeFrozen() && TBPS() && TBPS()->GazeState == ETBGazeState::Gazed;
}

void ATBCharacter::OnRep_EscapeVehicle()
{
	ApplyState();
}

bool ATBCharacter::IsPhysicsLocked() const
{
	if (EscapeVehicle) return true;
	const auto* MatchInfo = TB::GS(GetWorld());
	const auto* ToyPlayerInfo = TBPS();
	if (MatchInfo && MatchInfo->Phase == ETBPhase::Lobby && MatchInfo->bTravelPending) return true;
	if (MatchInfo && MatchInfo->IsIgniting()) return true;
	if (MatchInfo && MatchInfo->IsPreparing() && (!ToyPlayerInfo || ToyPlayerInfo->Team != ETBTeam::Toy)) return true;
	if (MatchInfo && (MatchInfo->Phase == ETBPhase::Results || MatchInfo->Phase == ETBPhase::Aborted))
	{
		if (MatchInfo->ResultStyle == ETBResultStyle::GardenDrive && !MatchInfo->IsResultRevealed() &&
		    ToyPlayerInfo && ToyPlayerInfo->Team == ETBTeam::Toy && MatchInfo->EscapedInVehicle(ToyPlayerInfo))
			return MatchInfo->ResultElapsed() < ATBGardenDrive::ParkTime;
		return !IsCelebrating();
	}
	return ToyPlayerInfo && ToyPlayerInfo->Team == ETBTeam::Toy &&
	       (ToyPlayerInfo->ToyState == ETBToyState::Grabbed || ToyPlayerInfo->ToyState == ETBToyState::Carried ||
	        ToyPlayerInfo->ToyState == ETBToyState::Storing);
}

bool ATBCharacter::IsMovementLocked() const
{
	const auto* State = TB::GS(GetWorld());
	if (State && State->Phase == ETBPhase::Results && State->ResultStyle == ETBResultStyle::GardenDrive && !State->IsResultRevealed())
		return true;
	return IsPhysicsLocked() || IsGazeFrozen() || IsToyFallen();
}

// 同期された状態から、体格・衝突・移動モードをそろえる。
void ATBCharacter::ApplyState()
{
	const auto* ToyPlayerInfo = TBPS();
	if (!ToyPlayerInfo)
	{
		return;
	}
	if (MovementTeam != ToyPlayerInfo->Team)
	{
		if (HasAuthority() || IsLocallyControlled())
		{
			UnCrouch();
			GetCharacterMovement()->UnCrouch(false);
		}
		MovementTeam = ToyPlayerInfo->Team;
	}
	const bool Toy = ToyPlayerInfo->Team == ETBTeam::Toy;
	// ToyPawnはConfig/DefaultEngine.iniで定義する専用オブジェクトチャンネル。
	GetCapsuleComponent()->SetCollisionObjectType(Toy ? ECC_GameTraceChannel1 : ECC_Pawn);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_GameTraceChannel1, Toy ? ECR_Block : ECR_Ignore);
	ApplyComfortBody(Toy);
	UpdateAppearance(Toy);
	UClass* Look = !Toy && GetNetMode() != NM_DedicatedServer
	    ? HumanAppearance.ResolveLook(*this, ToyPlayerInfo->HumanAppearance) : nullptr;
	if (HumanVisual->GetChildActorClass() != Look)
	{
		RestoreEmoteHair();
		FTBHumanAppearance::ReplaceModel(*this, Look, LoadedChildMesh != nullptr);
	}
	FTBHumanAppearance::UpdateVisibility(*this, Toy, LoadedChildMesh != nullptr);
	UpdateHairEmote();
	const bool Held = EscapeVehicle || ToyPlayerInfo->ToyState == ETBToyState::Grabbed ||
	                  ToyPlayerInfo->ToyState == ETBToyState::Carried ||
	                  ToyPlayerInfo->ToyState == ETBToyState::Storing;
	GetCapsuleComponent()->SetCollisionEnabled(Held ? ECollisionEnabled::NoCollision
	                                                : ECollisionEnabled::QueryAndPhysics);
	const bool PhysicsLocked = IsPhysicsLocked();
	auto* Movement = GetCharacterMovement();

	const auto& Feel = TB::CharacterData();
	Movement->MaxStepHeight = Toy ? Feel.Toy.MaxStepHeight : Feel.Human.MaxStepHeight;
	Movement->JumpZVelocity = Toy ? Feel.Toy.JumpVelocity : Feel.Human.JumpVelocity;
	if (PhysicsLocked)
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
		StopJumping();
	}
	else if (IsGazeFrozen())
	{
		StopJumping();
		Movement->Velocity.X = 0;
		Movement->Velocity.Y = 0;
		Movement->Velocity.Z = TBRuleMath::FrozenVerticalSpeed(Movement->Velocity.Z);
		if (Movement->MovementMode != MOVE_Custom || Movement->CustomMovementMode != 1)
		{
			Movement->SetMovementMode(MOVE_Custom, 1);
		}
	}
	else if (bWasPhysicsLocked || Movement->MovementMode == MOVE_None ||
	         (Movement->MovementMode == MOVE_Custom && Movement->CustomMovementMode == 1))
	{
		Movement->SetMovementMode(MOVE_Falling);
	}
	ApplyComfortMovement(Toy);
	bWasPhysicsLocked = PhysicsLocked;
}

bool ATBCharacter::HasHumanLook() const
{
	const auto* Info = TBPS();
	if (!Info || Info->Team == ETBTeam::Toy || GetNetMode() == NM_DedicatedServer || Info->HumanAppearance.IsNull()) return true;
	return HumanVisual->GetChildActorClass() && HumanVisual->GetChildActorClass() == Info->HumanAppearance.Get();
}

void ATBCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	ApplyState();
}

void ATBCharacter::PossessedBy(AController* PlayerController)
{
	InvalidateHumanLook();
	Super::PossessedBy(PlayerController);
	ApplyState();
}

void ATBCharacter::UnPossessed()
{
	if (HasAuthority() && IsValid(CarriedItem)) CarriedItem->ReturnToPlacement();
	HideFirstPersonHands();
	InvalidateHumanLook();
	Super::UnPossessed();
}

bool ATBCharacter::CanBeFrozenBy(const ATBCharacter* Observer) const
{
	return !EscapeVehicle && Observer && !ATBRoomLighting::ProtectsFromGaze(GetWorld(), GetActorLocation(), Observer->GetActorLocation(), this);
}

void ATBCharacter::SetFrozen(bool bFrozen)
{
	if (!HasAuthority() || !TBPS() || TBPS()->bFrozen == bFrozen)
	{
		return;
	}
	TBPS()->bFrozen = bFrozen;
	if (bFrozen)
		if (auto* Achievements = UTBRoundAchievements::Find(GetWorld())) Achievements->OnFrozen(TBPS());
	TBPS()->ForceNetUpdate();
	ApplyState();
	StateVisualChanged();
	if (bFrozen)
	{
		ClearHeldInteraction();
	}
	if (TBPS()->ToyState == ETBToyState::Free && !Carrier)
	{
		UTBAudioEvents::Emit(this, bFrozen ? ETBSoundEvent::Frozen : ETBSoundEvent::Thawed,
		                    TBPS(), GetActorLocation());
	}
}

void ATBCharacter::SetToyState(ETBToyState NewState)
{
	if (!HasAuthority() || !TBPS())
	{
		return;
	}
	TBPS()->ToyState = NewState;
	TBPS()->ForceNetUpdate();
	ApplyState();
	StateVisualChanged();
	ForceNetUpdate();
}

void ATBCharacter::OnRep_Carrier()
{
	if (GripTickCarrier.IsValid())
	{
		RemoveTickPrerequisiteComponent(GripTickCarrier->GetMesh());
	}
	GripTickCarrier = Carrier;
	if (Carrier)
	{
		UTBMovement::Pulse(this, TB::ConfigData().Controls.CaughtPulse);
		UTBMovement::Pulse(Carrier, TB::ConfigData().Controls.CatchPulse);
		AddTickPrerequisiteComponent(Carrier->GetMesh());
	}
	if (Carrier)
	{
		AttachToComponent(Carrier->CarryAnchor, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		SetActorRelativeLocation(FVector(0, 0, -10));
	}
	else
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}
	ApplyState();
}

// 降ろす・収納はサーバーでCarrierを直接書くため、OnRepではなく毎フレーム差分を見る。
void ATBCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (IsValid(EscapeVehicle))
	{
		HideFirstPersonHands();
		CharacterCamera.ApplyDrivingView(DeltaTime, OutResult);
		return;
	}
	if (IsCelebrating())
	{
		HideFirstPersonHands();
		CharacterCamera.ApplyCelebrationView(OutResult);
		return;
	}
	CharacterCamera.ApplyGameplayView(DeltaTime, OutResult);
	UpdateFirstPersonHands(OutResult, DeltaTime);
	CharacterCamera.RememberGameplayView(OutResult);
}

void ATBCharacter::EndViewTarget(APlayerController* PC)
{
	Super::EndViewTarget(PC);
	if (PC == GetController()) HideFirstPersonHands();
}

void ATBCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBCharacter, Carrier);
	DOREPLIFETIME(ATBCharacter, CarriedToy);
	DOREPLIFETIME(ATBCharacter, CarriedDummy);
	DOREPLIFETIME(ATBCharacter, CarriedItem);
	DOREPLIFETIME(ATBCharacter, EscapeVehicle);
	DOREPLIFETIME(ATBCharacter, HumanLook);
	DOREPLIFETIME(ATBCharacter, Emote);
	DOREPLIFETIME_CONDITION(ATBCharacter, ContactItem, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ATBCharacter, ItemProgress, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ATBCharacter, StoreStarted, COND_OwnerOnly);
}

// 進捗と捕獲状態の確定はサーバー側だけで進める。
void ATBCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateHumanLook();
	UpdateEmote();
	ApplyState();
	if (CharacterCamera.UpdateCarryCamera()) UpdateAppearance(TBPS() && TBPS()->Team == ETBTeam::Toy);
	if (IsCelebrating())
	{
		Body->SetOwnerNoSee(false);
		GetMesh()->SetOwnerNoSee(false);
	}
	if (IsHuman())
	{
		CarryAnchor->SetWorldRotation(GetActorRotation());
	}

	if (!HasAuthority())
	{
		return;
	}
	if (const auto* Match = TB::GS(GetWorld()); Match && Match->IsIgniting()) return;
	if (CanAct() && EscapeVehicle && VehicleExitStarted >= 0 &&
	    GetWorld()->GetTimeSeconds() - VehicleExitStarted >= FMath::Max(.1f, EscapeVehicle->Data().ExitHoldSeconds))
	{
		VehicleExitStarted = -1;
		EscapeVehicle->Leave(this);
	}
	auto* ToyPlayerInfo = TBPS();
	if (!ToyPlayerInfo)
	{
		return;
	}
	UpdateItemContact(DeltaSeconds);
	if (!TB::Playing(GetWorld()))
	{
		ClearHeldInteraction();
		return;
	}
	if (!IsValid(CarriedToy))
	{
		UpdateCarriedDummy();
		return;
	}
	auto* ToyPlayerState = CarriedToy->TBPS();
	if (!ToyPlayerState)
	{
		DropToy();
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (ToyPlayerState->ToyState == ETBToyState::Grabbed && Now >= GrabEnds)
	{
		CarriedToy->SetToyState(ETBToyState::Carried);
		UTBAudioEvents::Emit(this, ETBSoundEvent::CarryLift, TBPS(), FVector::ZeroVector);
		UTBAudioEvents::Emit(this, ETBSoundEvent::CarryLift, CarriedToy->TBPS(), FVector::ZeroVector);
	}
	if (ToyPlayerState->ToyState == ETBToyState::Storing)
	{
		auto* MatchInfo = TB::GS(GetWorld());
		auto* Box = MatchInfo ? MatchInfo->Box.Get() : nullptr;
		if (!bHoldingInteract || !Box || !Box->CanStoreFrom(this))
		{
			ClearHeldInteraction();
			return;
		}
		if (Now - StoreStarted >= TB::Rules().Box.StoreSeconds && Box->Store(CarriedToy))
		{
			CarriedToy = nullptr;
			ClearHeldInteraction();
			ApplyState();
		}
	}
}

void ATBCharacter::ClearHeldInteraction()
{
	bLocalHoldingInteract = false;
	if (HasAuthority())
		for (TActorIterator<ATBWalkieTalkie> It(GetWorld()); It; ++It) It->StopTransmitting(this);
	if (HasAuthority() && CarriedDummy && StoreStarted >= 0)
	{
		UTBAudioEvents::Emit(this, ETBSoundEvent::StoreCancel, TBPS(), FVector::ZeroVector);
	}
	bHoldingInteract = false;
	bRescuing = false;
	StoreStarted = -1;
	if (HasAuthority() && IsValid(CarriedToy) && CarriedToy->TBPS() &&
	    CarriedToy->TBPS()->ToyState == ETBToyState::Storing)
	{
		CarriedToy->SetToyState(ETBToyState::Carried);
		UTBAudioEvents::Emit(this, ETBSoundEvent::StoreCancel, TBPS(), FVector::ZeroVector);
	}
}

// 壁への埋まり込みを避け、前方に空きがなければ自分の位置へ落とす。
void ATBCharacter::DropToy()
{
	if (!HasAuthority())
	{
		return;
	}
	ATBCharacter* Toy = CarriedToy;
	if (CarriedDummy)
	{
		CarriedDummy->PutDown();
	}
	if (!IsValid(Toy))
	{
		CarriedToy = nullptr;
		return;
	}
	// 人間との衝突は無効なので、自分の位置を落下先の候補にする。
	FVector DropPosition = GetActorLocation();
	if (UWorld* World = GetWorld())
	{
		const FVector DesiredPosition =
		    DropPosition + FRotator(0, GetControlRotation().Yaw, 0).Vector() * TB::Rules().Aim.DropDistance;
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(TBDrop), false, this);
		Params.AddIgnoredActor(Toy);
		if (!World->SweepSingleByChannel(
		        Hit, DropPosition, DesiredPosition, FQuat::Identity, ECC_GameTraceChannel1,
		        FCollisionShape::MakeCapsule(Toy->GetCapsuleComponent()->GetScaledCapsuleRadius(),
		                                     Toy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),
		        Params))
		{
			DropPosition = DesiredPosition;
		}
	}
	UTBAudioEvents::Emit(this, ETBSoundEvent::CarryDrop, TBPS(), FVector::ZeroVector);
	UTBAudioEvents::Emit(this, ETBSoundEvent::CarryDrop, Toy->TBPS(), FVector::ZeroVector);
	Toy->Carrier = nullptr;
	Toy->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Toy->SetActorLocation(DropPosition, false, nullptr, ETeleportType::TeleportPhysics);
	Toy->SetToyState(ETBToyState::Free);
	CarriedToy = nullptr;
	ClearHeldInteraction();
	ApplyState();
	Toy->ForceNetUpdate();
}

// Eキーの要求を検証し、人間は収納・捕獲、おもちゃは救助を開始する。
void ATBCharacter::ServerInteract_Implementation()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (EscapeVehicle)
	{
		if (CanAct()) VehicleExitStarted = Now;
		return;
	}
	if (Now - LastRequest < .12 || !CanAct())
	{
		return;
	}
	LastRequest = Now;
	if (IsValid(CarriedItem))
	{
		if (!CarriedItem->PutDown(this))
		{
			TB::Notice(this, TEXT("ここには置けません。"));
		}
		return;
	}
	const FTBInteractionTarget Target = TB::FindInteractionTarget(this);
	if (Target.HandleItemInteraction(*this)) return;
	bHoldingInteract = true;
	auto* MatchInfo = TB::GS(GetWorld());
	ATBBox* Box = MatchInfo ? MatchInfo->Box.Get() : nullptr;
	if (IsHuman())
	{
		if (CarriedDummy)
		{
			BeginDummyStorage();
			return;
		}
		if (CarriedToy)
		{
			if (Box && Box->CanStoreFrom(this) && CarriedToy->TBPS() &&
			    CarriedToy->TBPS()->ToyState == ETBToyState::Carried)
			{
				StoreStarted = Now;
				CarriedToy->SetToyState(ETBToyState::Storing);
			}
			return;
		}
		if (auto* Dummy = Cast<ATBDummyToy>(Target.Actor))
		{
			Dummy->PickUp(this);
			return;
		}
		auto* ClosestToy = Cast<ATBCharacter>(Target.Actor);
		if (ClosestToy)
		{
			ClosestToy->ClearHeldInteraction();
			CarriedToy = ClosestToy;
			ClosestToy->Carrier = this;
			ClosestToy->SetFrozen(false);
			ClosestToy->SetToyState(ETBToyState::Grabbed);
			ClosestToy->OnRep_Carrier();
			ClosestToy->ForceNetUpdate();
			GrabEnds = Now + TB::Rules().Aim.GrabSeconds;
			ApplyState();
			UTBAudioEvents::Emit(this, ETBSoundEvent::Capture, ClosestToy->TBPS(), ClosestToy->GetActorLocation());
			UTBAudioEvents::Emit(this, ETBSoundEvent::TeamNotice, ClosestToy->TBPS(), FVector::ZeroVector);
		}
		else if (!TryPush())
		{
			TB::Notice(this, TEXT("No toy in reach."));
		}
	}
	else if (Box && Box->InRange(this) && Box->HasPrisoners())
	{
		bRescuing = true;
	}
}

void ATBCharacter::ServerReleaseInteract_Implementation()
{
	VehicleExitStarted = -1;
	ClearHeldInteraction();
}

void ATBCharacter::ServerVehicleInput_Implementation(FVector2D Input)
{
	if (IsValid(EscapeVehicle) && CanAct()) EscapeVehicle->SetDrivingInput(this, Input);
}

void ATBCharacter::RequestLeaveVehicle()
{
	if (IsValid(EscapeVehicle)) ServerLeaveVehicle(EscapeVehicle);
}

void ATBCharacter::ServerLeaveVehicle_Implementation(ATBEscapeVehicle* Vehicle)
{
	if (IsValid(Vehicle) && EscapeVehicle == Vehicle && CanAct()) Vehicle->Leave(this);
}

void ATBCharacter::ServerDrop_Implementation()
{
	if (TB::Playing(GetWorld()))
	{
		if (IsValid(CarriedItem))
		{
			CarriedItem->PutDown(this);
			return;
		}
		DropToy();
	}
}

void ATBCharacter::RequestInteract()
{
	if (CanAct())
	{
		bLocalHoldingInteract = IsLocallyControlled();
		StartHandAction(EHandAction::Reach);
		ServerInteract();
	}
}

void ATBCharacter::ReleaseInteract()
{
	bLocalHoldingInteract = false;
	ServerReleaseInteract();
}

void ATBCharacter::RequestDrop()
{
	if (HasCarriedToy()) StartHandAction(EHandAction::Release);
	ServerDrop();
}

void ATBCharacter::RequestTaunt()
{
	if (IsLocallyControlled() && CanAct() && TBPS()->Team == ETBTeam::Toy)
	{
		StartHandAction(EHandAction::Taunt);
		ServerTaunt();
	}
}

void ATBCharacter::RequestPush()
{
	if (IsLocallyControlled() && CanAct() && TBPS()->Team == ETBTeam::Toy)
	{
		StartHandAction(EHandAction::Push);
		ServerPush();
	}
}

void ATBCharacter::ServerPush_Implementation()
{
	if (!IsHuman()) TryPush();
}

bool ATBCharacter::TryPush()
{
	if (!HasAuthority() || !CanAct()) return false;
	const bool bHuman = IsHuman();
	if (!bHuman && TBPS()->Team != ETBTeam::Toy) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastPushTime < .45) return false;
	LastPushTime = Now;

	const FVector Start = GetActorLocation();
	const FVector Forward = FRotator(0, GetControlRotation().Yaw, 0).Vector();
	const float Reach = bHuman ? 78.f : 42.f;
	FCollisionObjectQueryParams Types(ECC_PhysicsBody);
	Types.AddObjectTypesToQuery(ECC_WorldDynamic);
	Types.AddObjectTypesToQuery(ECC_GameTraceChannel1);
	TArray<FHitResult> Contacts;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(TBToyPush), false, this);
	const FCollisionShape Shape = bHuman ? FCollisionShape::MakeCapsule(18.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight())
	                                   : FCollisionShape::MakeSphere(12.f);
	GetWorld()->SweepMultiByObjectType(Contacts, Start, Start + Forward * Reach, FQuat::Identity, Types, Shape, Query);
	for (const FHitResult& Hit : Contacts)
	{
		auto* Part = Hit.GetComponent();
		auto* Ally = Cast<ATBCharacter>(Hit.GetActor());
		if (!Part) continue;
		if (Ally)
		{
			if (bHuman || Part != Ally->GetCapsuleComponent() || !Ally->CanAct() || Ally->TBPS()->Team != ETBTeam::Toy) continue;
		}
		else if (!Part->ComponentHasTag(TEXT("TBPushable")) || !Part->IsSimulatingPhysics()) continue;
		if (bHuman && !Part->ComponentHasTag(TEXT("TBHandPushProp"))) continue;

		if (FVector::DotProduct(Forward, Part->Bounds.Origin - Start) <= 0.f) continue;
		const FVector Contact = Hit.bStartPenetrating ? Part->Bounds.Origin : FVector(Hit.ImpactPoint);
		if (!TB::ClearPath(this, Hit.GetActor(), Start, Contact)) continue;

		if (Ally)
			Ally->LaunchCharacter(Forward * 145.f + FVector::UpVector * 65.f, true, false);
		else if (Part->ComponentHasTag(TEXT("TBHandPushProp")) || Part->ComponentHasTag(TEXT("TBBumpProp")))
			Part->AddImpulseAtLocation(Forward * FMath::Min(Part->GetMass() * 160.f, bHuman ? 300.f : 60.f), Contact);
		else
			Part->AddImpulseAtLocation((Forward * 190.f + FVector::UpVector * 22.f) * Part->GetMass(), Contact);
		UTBAudioEvents::Emit(this, ETBSoundEvent::ToyPush, TBPS(), Contact);
		return true;
	}
	return false;
}

void ATBCharacter::ServerTaunt_Implementation()
{
	TryTaunt();
}

bool ATBCharacter::TryTaunt()
{
	if (!HasAuthority() || !CanAct() || TBPS()->Team != ETBTeam::Toy) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	const float Cooldown = TB::Rules().Toys.TauntCooldownSeconds;
	if (Now - LastTauntTime < Cooldown) return false;
	LastTauntTime = Now;
	UTBAudioEvents::Emit(this, ETBSoundEvent::ToyTaunt, TBPS(), GetActorLocation());
	if (auto* Achievements = UTBRoundAchievements::Find(GetWorld())) Achievements->OnTaunt(TBPS());
	return true;
}

void ATBCharacter::Forward(float InputValue)
{
	if (EscapeVehicle) return;
	if (!IsMovementLocked())
	{
		AddMovementInput(FRotator(0, TB::BookShot::MovementYaw(*this), 0).Vector(), InputValue);
	}
}

void ATBCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (EscapeVehicle)
	{
		ServerVehicleInput(Axis);
		return;
	}
	Forward(Axis.Y);
	Right(Axis.X);
}

void ATBCharacter::Look(const FInputActionValue& Value)
{
	const auto* PC = Cast<APlayerController>(GetController());
	if (const auto* HUD = PC ? Cast<ATBHUD>(PC->GetHUD()) : nullptr; HUD && HUD->IsChoosingEmote()) return;
	const FVector2D Axis = Value.Get<FVector2D>();
	Yaw(Axis.X);
	Pitch(Axis.Y);
}

void ATBCharacter::Right(float InputValue)
{
	if (EscapeVehicle) return;
	if (!IsMovementLocked())
	{
		AddMovementInput(FRotationMatrix(FRotator(0, TB::BookShot::MovementYaw(*this), 0)).GetUnitAxis(EAxis::Y), InputValue);
	}
}

// 運ばれている間は移動できないが、人間の周りを左右に回り込める。
void ATBCharacter::Yaw(float InputValue)
{
	if (!IsMovementLocked() || Carrier)
	{
		AddControllerYawInput(InputValue);
	}
}

// 運ばれている間の見下ろし角は掴まれた時点の値で固定する。
void ATBCharacter::Pitch(float InputValue)
{
	if (!IsMovementLocked())
	{
		AddControllerPitchInput(InputValue);
	}
}

void ATBCharacter::JumpPressed()
{
	if (!IsMovementLocked())
	{
		Jump();
	}
}

void ATBCharacter::JumpReleased()
{
	StopJumping();
}

void ATBCharacter::SetSprintRequested(bool bRequested)
{
	CastChecked<UTBMovement>(GetCharacterMovement())->bWantsToSprint = bRequested;
}

void ATBCharacter::SetGazeRequested(bool bRequested)
{
	CastChecked<UTBMovement>(GetCharacterMovement())->bWantsToGaze = bRequested;
}

bool ATBCharacter::IsGazing() const
{
	return IsHuman() && CastChecked<UTBMovement>(GetCharacterMovement())->bWantsToGaze;
}

// 押している間だけ凝視する。人間のIMCにだけあり、しゃがみと同じく動けるときだけ始める。
void ATBCharacter::GazePressed()
{
	if (IsHuman() && CanAct())
	{
		SetGazeRequested(true);
	}
}

void ATBCharacter::GazeReleased()
{
	SetGazeRequested(false);
}

void ATBCharacter::EmotePressed(ETBEmoteKind Kind)
{
	auto* PC = Cast<ATBController>(GetController());
	if (!PC || !PC->IsLocalController() || PC->GetPawn() != this || PC->IsChatOpen() ||
	    PC->IsLeaveMenuOpen() || !CanRequestEmote()) return;
	if (const auto* HUD = Cast<ATBHUD>(PC->GetHUD()); HUD && (HUD->IsChatBlocked() || HUD->IsStagePickerOpen())) return;
	if (Kind == ETBEmoteKind::WildDance)
	{
		// Secret fixed shortcut. Respect any existing player binding on zero.
		for (const FName Name : TB::Keys::All())
		{
			TB::FKeyboardKey Existing;
			if (TB::FindKeyboardKey(PC, Name, Existing) && Existing.Key == EKeys::Zero) return;
		}
		RequestEmote(Kind);
		return;
	}
	const FName Mapping = Kind == ETBEmoteKind::Wave ? TB::Keys::EmoteWave :
	    Kind == ETBEmoteKind::Cheer ? TB::Keys::EmoteCheer :
	    Kind == ETBEmoteKind::Dance ? TB::Keys::EmoteDance :
	    Kind == ETBEmoteKind::Surprise ? TB::Keys::EmoteSurprise :
	    Kind == ETBEmoteKind::HairDisappear ? TB::Keys::EmoteHairDisappear : NAME_None;
	TB::FKeyboardKey Row;
	// Newly registered defaults must not silently compete with an existing saved profile.
	// Read only: the user resolves conflicts through the existing controls page.
	if (Mapping.IsNone() || !TB::FindKeyboardKey(PC, Mapping, Row) ||
	    TB::CheckRemap(PC, Mapping, Row.Key).Result != TB::ERemapResult::OK) return;
	RequestEmote(Kind);
}

void ATBCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	Input->BindKey(EKeys::Q, IE_Pressed, this, &ATBCharacter::RequestLeaveVehicle).bConsumeInput = false;
	FInputKeyBinding SecretDance(FInputChord(EKeys::Zero), IE_Pressed);
	SecretDance.bConsumeInput = false;
	SecretDance.KeyDelegate.GetDelegateForManualSet().BindUObject(this, &ATBCharacter::EmotePressed, ETBEmoteKind::WildDance);
	Input->KeyBindings.Add(MoveTemp(SecretDance));
	if (auto* Enhanced = Cast<UEnhancedInputComponent>(Input))
	{
		const auto* Settings = GetDefault<UTBInputSettings>();
		if (const UInputAction* LookAction = Settings->LookAction.LoadSynchronous())
		{
			Enhanced->BindAction(LookAction, ETriggerEvent::Triggered, this, &ATBCharacter::Look);
		}
		if (const UInputAction* MoveAction = Settings->MoveAction.LoadSynchronous())
		{
			Enhanced->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ATBCharacter::Move);
		}
		if (const UInputAction* JumpAction = Settings->JumpAction.LoadSynchronous())
		{
			Enhanced->BindAction(JumpAction, ETriggerEvent::Started, this, &ATBCharacter::JumpPressed);
			// 離したときやIMCが外れたときはCompletedが来る。Canceledは今はほぼ来ないが、Holdなどのトリガーを足したときの予防。
			Enhanced->BindAction(JumpAction, ETriggerEvent::Completed, this, &ATBCharacter::JumpReleased);
			Enhanced->BindAction(JumpAction, ETriggerEvent::Canceled, this, &ATBCharacter::JumpReleased);
		}
		// 姿勢Actionを押している間、人間はしゃがみ、おもちゃは倒れる。キー設定行は陣営別。
		if (const UInputAction* CrouchAction = Settings->CrouchAction.LoadSynchronous())
		{
			Enhanced->BindAction(CrouchAction, ETriggerEvent::Started, this, &ATBCharacter::CrouchPressed);
			Enhanced->BindAction(CrouchAction, ETriggerEvent::Completed, this, &ATBCharacter::CrouchReleased);
			Enhanced->BindAction(CrouchAction, ETriggerEvent::Canceled, this, &ATBCharacter::CrouchReleased);
		}
		if (const UInputAction* SprintAction = Settings->SprintAction.LoadSynchronous())
		{
			auto* Movement = CastChecked<UTBMovement>(GetCharacterMovement());
			Enhanced->BindAction(SprintAction, ETriggerEvent::Started, Movement, &UTBMovement::SprintPressed);
			Enhanced->BindAction(SprintAction, ETriggerEvent::Completed, Movement, &UTBMovement::SprintReleased);
			Enhanced->BindAction(SprintAction, ETriggerEvent::Canceled, this, &ATBCharacter::SetSprintRequested, false);
		}
		// 凝視は人間のIMCにだけある。陣営が変わってIMCが外れるとCompletedが来て戻る。
		if (const UInputAction* GazeAction = Settings->GazeAction.LoadSynchronous())
		{
			Enhanced->BindAction(GazeAction, ETriggerEvent::Started, this, &ATBCharacter::GazePressed);
			Enhanced->BindAction(GazeAction, ETriggerEvent::Completed, this, &ATBCharacter::GazeReleased);
			Enhanced->BindAction(GazeAction, ETriggerEvent::Canceled, this, &ATBCharacter::GazeReleased);
		}
		// インタラクトは両方の陣営のIMCにある。置くは人間、挑発は人形のIMCにだけある。
		if (const UInputAction* InteractAction = Settings->InteractAction.LoadSynchronous())
		{
			Enhanced->BindAction(InteractAction, ETriggerEvent::Started, this, &ATBCharacter::RequestInteract);
			Enhanced->BindAction(InteractAction, ETriggerEvent::Completed, this, &ATBCharacter::ReleaseInteract);
			Enhanced->BindAction(InteractAction, ETriggerEvent::Canceled, this, &ATBCharacter::ReleaseInteract);
		}
		if (const UInputAction* DropAction = Settings->DropAction.LoadSynchronous())
		{
			Enhanced->BindAction(DropAction, ETriggerEvent::Started, this, &ATBCharacter::RequestDrop);
		}
		if (const UInputAction* TauntAction = Settings->TauntAction.LoadSynchronous())
		{
			Enhanced->BindAction(TauntAction, ETriggerEvent::Started, this, &ATBCharacter::RequestTaunt);
		}
		if (const UInputAction* PushAction = Settings->PushAction.LoadSynchronous())
		{
			Enhanced->BindAction(PushAction, ETriggerEvent::Started, this, &ATBCharacter::RequestPush);
		}
		if (const UInputAction* Action = Settings->EmoteWaveAction.LoadSynchronous())
			Enhanced->BindAction(Action, ETriggerEvent::Started, this, &ATBCharacter::EmotePressed, ETBEmoteKind::Wave);
		if (const UInputAction* Action = Settings->EmoteCheerAction.LoadSynchronous())
			Enhanced->BindAction(Action, ETriggerEvent::Started, this, &ATBCharacter::EmotePressed, ETBEmoteKind::Cheer);
		if (const UInputAction* Action = Settings->EmoteDanceAction.LoadSynchronous())
			Enhanced->BindAction(Action, ETriggerEvent::Started, this, &ATBCharacter::EmotePressed, ETBEmoteKind::Dance);
		if (const UInputAction* Action = Settings->EmoteSurpriseAction.LoadSynchronous())
			Enhanced->BindAction(Action, ETriggerEvent::Started, this, &ATBCharacter::EmotePressed, ETBEmoteKind::Surprise);
		if (const UInputAction* Action = Settings->EmoteHairDisappearAction.LoadSynchronous())
			Enhanced->BindAction(Action, ETriggerEvent::Started, this, &ATBCharacter::EmotePressed, ETBEmoteKind::HairDisappear);
	}
}

void ATBCharacter::ApplyInterruption()
{
	if (!HasAuthority())
	{
		return;
	}
	auto* GameMode = GetWorld()->GetAuthGameMode<ATBGameMode>();
	if (!GameMode || !GameMode->bAllowInterference || !TB::Playing(GetWorld()))
	{
		return;
	}
	const bool bWasStoring = HasCarriedToy() && StoreStarted >= 0;
	ClearHeldInteraction();
	if (bWasStoring)
	{
		DropToy();
	}
}

// 接触中の対象を維持する。凍結中は進捗を保持し、接触が切れたらリセットする。
void ATBCharacter::UpdateItemContact(float DeltaSeconds)
{
	if (!HasAuthority())
	{
		return;
	}
	auto* ToyPlayerInfo = TBPS();
	const auto* State = TB::GS(GetWorld());
	const bool Eligible = TB::Playing(GetWorld()) && State && !State->IsPreparing() && ToyPlayerInfo && ToyPlayerInfo->Team == ETBTeam::Toy &&
	                      ToyPlayerInfo->ToyState == ETBToyState::Free;
	if (!Eligible)
	{
		ContactItem = nullptr;
		ItemProgress = 0;
		return;
	}
	if (!IsValid(ContactItem) || !ContactItem->Touches(this))
	{
		ContactItem = nullptr;
		ItemProgress = 0;
		float ClosestDistanceSquared = MAX_flt;
		TSet<AActor*> Overlaps;
		GetOverlappingActors(Overlaps, ATBPickup::StaticClass());
		for (AActor* Actor : Overlaps)
		{
			ATBPickup* Pickup = CastChecked<ATBPickup>(Actor);
			const float DistanceSquared = FVector::DistSquared(GetActorLocation(), Pickup->GetActorLocation());
			if (DistanceSquared < ClosestDistanceSquared && Pickup->Touches(this))
			{
				ContactItem = Pickup;
				ClosestDistanceSquared = DistanceSquared;
			}
		}
	}
	if (!ContactItem)
	{
		return;
	}
	ItemProgress = TBRuleMath::AdvanceContact(ItemProgress, DeltaSeconds, TB::Rules().Pickup.CollectSeconds, true,
	                                          ToyPlayerInfo->bFrozen, true);
	if (ItemProgress >= 1.f && ContactItem->Take(this))
	{
		ContactItem = nullptr;
		ItemProgress = 0;
	}
}
