#include "TBHumanEntrance.h"
#include "Audio/TBAudioSubsystem.h"
#include "Components/AudioComponent.h"
#include "Data/TBCinematicShots.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/SceneComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/TBGameState.h"
#include "Core/TBGameHelpers.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Character/TBCharacter.h"
#include "Character/TBCharacterGeometry.h"
#include "GameFramework/PlayerStart.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

void ATBHumanEntrance::HideHumansForEntrance(TSet<FPrimitiveComponentId>& Hidden)
{
	// Human split-screen views share the roster and attachments for this rendered frame.
	if (HiddenHumansFrame != GFrameCounter)
	{
		HiddenHumansFrame = GFrameCounter;
		HiddenHumanParts.Reset();
		for (TActorIterator<ATBCharacter> It(GetWorld()); It; ++It)
		{
			if (!It->IsHuman()) continue;
			It->ForEachComponent<UPrimitiveComponent>(true, [this](UPrimitiveComponent* Part)
			{
				HiddenHumanParts.Add(Part->GetPrimitiveSceneId());
			});
		}
	}
	Hidden.Append(HiddenHumanParts);
}

ATBHumanEntrance::ATBHumanEntrance()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	static ConstructorHelpers::FObjectFinder<USoundBase> CloseSound(TEXT("/Game/Audio/SE/Story/CloseDoor.CloseDoor"));
	DoorCloseSound = CloseSound.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> Peek(TEXT("/Game/UI/Endings/Entrance/S_HumanPeek"));
	PeekFoley = Peek.Object;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	ApproachStart = CreateDefaultSubobject<USceneComponent>(TEXT("ApproachStart"));
	ApproachStart->SetupAttachment(Root);
	ApproachStart->SetRelativeLocation(FVector(-600, 0, 150));
	ApproachEnd = CreateDefaultSubobject<USceneComponent>(TEXT("ApproachEnd"));
	ApproachEnd->SetupAttachment(Root);
	ApproachEnd->SetRelativeLocation(FVector(-100, 0, 150));
	DoorLeaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorLeaf"));
	DoorLeaf->SetupAttachment(Root);
	DoorLeaf->SetMobility(EComponentMobility::Movable);
	DoorLeaf->SetCollisionProfileName(TEXT("BlockAll"));
	DoorLeaf->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OpenDoorTransform = FTransform(FRotator(0, 90, 0));
}

void ATBHumanEntrance::PlayLocalPeekSound(uint32 Round, float Seconds, double PreparationSeconds)
{
	using namespace TB::EntranceShot;
	if (!PeekFoley || LastPeekSoundRound == Round) return;
	LastPeekSoundRound = Round;
	if (PeekSound.IsValid()) PeekSound->Stop();
	const auto* Audio = UGameInstance::GetSubsystem<UTBAudioSubsystem>(GetGameInstance());
	const float Volume = Audio ? Audio->GetCategoryVolume(ETBAudioCategory::Effects) : 1.f;
	if (Volume <= 0.f) return;
	const float SourceRate = RecordedPeekSeconds / PeekEnd;
	const float Pitch = SourceRate * AuthoredSeconds / FMath::Max(.1, PreparationSeconds);
	PeekSound = UGameplayStatics::SpawnSound2D(this, PeekFoley, Volume, Pitch, Seconds * SourceRate);
}

void ATBHumanEntrance::PlayLocalDoorCloseSound(uint32 Round)
{
	// 分割画面のカメラが同じ扉を閉じても、端末のスピーカーでは一度だけ鳴らす。
	if (!DoorCloseSound || (LastDoorSoundRound.IsSet() && LastDoorSoundRound.GetValue() == Round)) return;
	LastDoorSoundRound = Round;
	const auto* Audio = UGameInstance::GetSubsystem<UTBAudioSubsystem>(GetGameInstance());
	const float Volume = Audio ? Audio->GetCategoryVolume(ETBAudioCategory::Effects) : 1.f;
	if (Volume <= 0.f) return;
	// CloseDoor の最初の打音は約0.16秒。戸板が枠に当たるフレームから聞かせる。
	UGameplayStatics::PlaySound2D(this, DoorCloseSound, .65f * Volume, 1.f, .15f);
}

void ATBHumanEntrance::SetPreparing(bool Closed)
{
	if (bDoorApplied && bDoorClosed == Closed) return;
	bDoorApplied = true; bDoorClosed = Closed;
	DoorLeaf->SetRelativeTransform(Closed ? ClosedDoorTransform : OpenDoorTransform);
	DoorLeaf->SetCollisionEnabled(Closed ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

void ATBHumanEntrance::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const auto* State = TB::GS(GetWorld());
	const bool Preparing = State && State->IsPreparing();
	if (!Preparing && PeekSound.IsValid())
	{
		PeekSound->Stop();
		PeekSound.Reset();
	}
	if (HasAuthority() && StairwellExtent.GetMin() > 0.)
	{
		const bool Active = State && State->Phase == ETBPhase::Playing && State->HidePreparation.bValid;
		const bool Secure = !Preparing && (bHatchSecured || (Active && IsStairwellClear()));
		if (Secure != bHatchSecured)
		{
			bHatchSecured = Secure;
			ForceNetUpdate();
		}
	}
	SetPreparing(Preparing || bHatchSecured);
}

bool ATBHumanEntrance::IsStairwellClear() const
{
	const UStaticMesh* Lid = DoorLeaf->GetStaticMesh();
	if (!Lid) return false;
	const FTransform RootTransform = Root->GetComponentTransform();
	const FBox Stairwell = FBox(-StairwellExtent, StairwellExtent).TransformBy(RootTransform);
	const FBox Opening = Lid->GetBoundingBox().TransformBy(ClosedDoorTransform * RootTransform).ExpandBy(4.);
	for (TActorIterator<ATBCharacter> It(GetWorld()); It; ++It)
	{
		const FBox Body = It->GetCapsuleComponent()->Bounds.GetBox();
		if (Stairwell.Intersect(Body) || Opening.Intersect(Body)) return false;
	}
	return true;
}

void ATBHumanEntrance::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBHumanEntrance, bHatchSecured);
}

ATBHumanEntrance* ATBHumanEntrance::Find(const UWorld* World)
{
	// Use the same authored leader on server and clients, independent of actor iteration order.
	ATBHumanEntrance* First = nullptr;
	for (TActorIterator<ATBHumanEntrance> It(World); It; ++It)
		if (!First || It->GetName().Compare(First->GetName()) < 0) First = *It;
	return First;
}

bool ATBHumanEntrance::ValidateGroup(int32 Capacity, FString& Error) const
{
	for (TActorIterator<ATBHumanEntrance> It(GetWorld()); It; ++It)
	{
		// Duplicated door leaves share one ordered set of player starts. Each leaf keeps
		// its own mesh, transform and preparation animation, but does not add a spawn group.
		if (It->DoorSlots != DoorSlots)
		{ Error = TEXT("複数のドアは同じ順序の開始位置を設定してください。"); return false; }
		if (!It->Validate(Capacity, Error)) return false;
	}
	return true;
}

bool ATBHumanEntrance::Validate(int32 Capacity, FString& Error) const
{
	if (!FMath::IsFinite(FootstepIntervalSeconds) || FootstepIntervalSeconds < .1f)
	{ Error = TEXT("入口の足音間隔は0.1秒以上にしてください。"); return false; }
	if (Capacity < 1 || DoorSlots.Num() < Capacity)
	{ Error = TEXT("入口の人数分の開始位置が不足しています。"); return false; }
	TSet<const AActor*> Seen;
	for (const auto& Slot : DoorSlots)
	{
		if (!IsValid(Slot) || Slot->GetWorld() != GetWorld() || Seen.Contains(Slot.Get()) ||
		    Slot->GetActorLocation().ContainsNaN())
		{ Error = TEXT("入口の開始位置が無効または重複しています。"); return false; }
		Seen.Add(Slot.Get());
	}
	if (ApproachStart->GetComponentLocation().ContainsNaN() || ApproachEnd->GetComponentLocation().ContainsNaN())
	{ Error = TEXT("入口カメラの位置が無効です。"); return false; }
	if (!DoorLeaf->GetStaticMesh() || ClosedDoorTransform.ContainsNaN() || OpenDoorTransform.ContainsNaN())
	{ Error = TEXT("入口の扉のmeshと閉・開transformを設定してください。"); return false; }
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TBEntranceSlots), false, this);
	for (TActorIterator<ATBCharacter> It(GetWorld()); It; ++It) Params.AddIgnoredActor(*It);
	for (const auto& Slot : DoorSlots) Params.AddIgnoredActor(Slot.Get());
	// Use the same standing capsule as the character, including before participants are assigned roles.
	const FVector HumanExtent(TBCharacterGeometry::HumanRadius, TBCharacterGeometry::HumanRadius,
	    TBCharacterGeometry::HumanHalfHeight);
	const FBox ClosedBounds = DoorLeaf->GetStaticMesh()->GetBoundingBox().TransformBy(ClosedDoorTransform * Root->GetComponentTransform());
	for (int32 Index = 0; Index < DoorSlots.Num(); ++Index)
	{
		const FVector Position = DoorSlots[Index]->GetActorLocation();
		if (ClosedBounds.Intersect(FBox(Position - HumanExtent, Position + HumanExtent)) ||
		    !TB::SupportsCapsule(GetWorld(), Position, TBCharacterGeometry::HumanRadius,
		        TBCharacterGeometry::HumanHalfHeight, ECC_Pawn, Params))
		{ Error = TEXT("入口の開始位置に安全な床・頭上空間がありません。"); return false; }
		for (int32 Other = 0; Other < Index; ++Other)
		{
			const FVector Delta = Position - DoorSlots[Other]->GetActorLocation();
			if (Delta.SizeSquared2D() < FMath::Square(2.f * TBCharacterGeometry::HumanRadius) && FMath::Abs(Delta.Z) < 2.f * TBCharacterGeometry::HumanHalfHeight)
			{ Error = TEXT("入口の開始位置どうしが重なっています。"); return false; }
		}
	}
	return true;
}

bool ATBHumanEntrance::CameraPose(float Alpha, FVector& Location, FRotator& Rotation) const
{
	if (!ApproachStart || !ApproachEnd) return false;
	Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
	Location = FMath::Lerp(ApproachStart->GetComponentLocation(), ApproachEnd->GetComponentLocation(), Alpha);
	Rotation = FQuat::Slerp(ApproachStart->GetComponentQuat(), ApproachEnd->GetComponentQuat(), Alpha).Rotator();
	return !Location.ContainsNaN() && !Rotation.ContainsNaN();
}
