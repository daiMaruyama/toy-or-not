// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBToyCharacter.h"
#include "TBToyPresentation.h"
#include "Components/CapsuleComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/TBPlayerState.h"
#include "Core/TBGameState.h"
#include "Core/TBGameHelpers.h"
#include "GamePlay/Items/TBGardenDrive.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"

ATBToyCharacter::ATBToyCharacter(const FObjectInitializer& Init) : Super(Init)
{
	ToyVisual = CreateDefaultSubobject<UChildActorComponent>(TEXT("ToyVisual"));
	ToyVisual->SetupAttachment(GetMesh());
}

void ATBToyCharacter::ChooseRandomToy()
{
	// おもちゃ側の抽選は、サーバーで一度だけ行う。
	if (!HasAuthority() || !TBPS() || TBPS()->Team != ETBTeam::Toy || SelectedToyIndex != INDEX_NONE)
	{
		return;
	}
	SelectedToyIndex = TBToyPresentation::SelectToy(ToyCatalogue);
	if (SelectedToyIndex == INDEX_NONE) return;
	RefreshToyPresentation();
	ForceNetUpdate();
}

void ATBToyCharacter::RefreshToyPresentation()
{
	if (TBPS())
	{
		UpdateAppearance(TBPS()->Team == ETBTeam::Toy);
	}
}

void ATBToyCharacter::UpdateAppearance(bool bToy)
{
	if (!bToy)
	{
		if (ToyVisual->GetChildActorClass())
		{
			ToyVisual->SetChildActorClass(nullptr);
		}
		AppliedVisual.Reset();
		FallenSupport = {};
		// 人間の間は Tick で傾きを戻さないので、ここで立たせる。残すと人間の視点が倒れたままになる。
		FallenAngle = 0;
		// 人間のCarryAnchor補正は専用サーバーでも必要。
		Super::UpdateAppearance(false);
		return;
	}
	// 専用サーバーで省略するのは、おもちゃの表示処理だけ。
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	UClass* VisualClass = ToyCatalogue.IsValidIndex(SelectedToyIndex) ? ToyCatalogue[SelectedToyIndex].Get() : nullptr;
	if (ToyVisual->GetChildActorClass() != VisualClass)
	{
		ToyVisual->SetChildActorClass(VisualClass);
	}
	if (!bAppearanceInitialized || !bShowingToy)
	{
		bAppearanceInitialized = true;
		bShowingToy = true;
		Body->SetVisibility(false);
		GetMesh()->SetSkeletalMesh(nullptr);
		CarryAnchor->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform);
		GetMesh()->SetRelativeTransform(FTransform(FVector(0, 0, -13 * TBToyPresentation::SizeScale)));
		ToyVisual->SetRelativeScale3D(FVector(TBToyPresentation::SizeScale));
		CacheInitialMeshOffset(GetMesh()->GetRelativeLocation(), FRotator::ZeroRotator);
		CarryAnchor->SetRelativeLocation(FVector(95, 0, 23));
		CarryAnchor->SetRelativeRotation(FRotator::ZeroRotator);
		const float Clearance =
		    (UCharacterMovementComponent::MIN_FLOOR_DIST + UCharacterMovementComponent::MAX_FLOOR_DIST) * .5f;
		ToyVisual->SetRelativeLocation(FVector(0, 0, -Clearance));
	}
	auto* Visual = ToyVisual->GetChildActor();
	if (!Visual)
	{
		AppliedVisual.Reset();
		return;
	}
	// 子どものアップから本人へ切り替える前に、一人称用の非表示を解除しておく。
	const auto* Match = TB::GS(GetWorld());
	const bool bOnMomStage = Match && Match->Phase == ETBPhase::Results && Match->ResultStyle == ETBResultStyle::MomArrival;
	const bool bOwnerNoSee = GetMesh()->bOwnerNoSee && !bOnMomStage;
	const bool bPause = IsMovementLocked();
	// 親から毎フレーム呼ばれても、各パーツへの反映は状態が変わったときだけにする。
	if (AppliedVisual.Get() == Visual && bAppliedOwnerNoSee == bOwnerNoSee && bAppliedPause == bPause)
	{
		return;
	}
	Visual->SetOwner(this);
	if (AppliedVisual.Get() != Visual)
	{
		TBToyPresentation::Initialize(Visual);
	}
	TInlineComponentArray<UPrimitiveComponent*> Parts(Visual);
	for (auto* Part : Parts)
	{
		Part->SetOwnerNoSee(bOwnerNoSee);
		if (auto* PartMesh = Cast<USkeletalMeshComponent>(Part))
		{
			PartMesh->bPauseAnims = bPause;
		}
	}
	AppliedVisual = Visual;
	bAppliedOwnerNoSee = bOwnerNoSee;
	bAppliedPause = bPause;
}

float ATBToyCharacter::GetFallenViewPitch() const
{
	// 体が前へ倒れるおもちゃ（テディ）は床を見る。仰向けと横倒しは天井を見る。
	return TBToyPresentation::FallRotation(ToyVisual->GetChildActor(), 90.f).Pitch < 0.f ? -90.f : 90.f;
}

void ATBToyCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!TBPS() || TBPS()->Team != ETBTeam::Toy)
	{
		return;
	}
	if ((EscapeVehicle || DismountBlend < 1.f) && GetNetMode() != NM_DedicatedServer)
	{
		const auto* State = TB::GS(GetWorld());
		float Next = 1.f;
		if (State && State->Phase == ETBPhase::Results && State->ResultStyle == ETBResultStyle::GardenDrive)
			Next = EscapeVehicle ? 0.f : FMath::Min(1.f, DismountBlend + DeltaSeconds / ATBGardenDrive::DismountGrowSeconds);
		if (Next != DismountBlend)
		{
			DismountBlend = Next;
			// 見た目だけを拡大し、降車位置やカプセルの寸法は保つ。
			ToyVisual->SetRelativeScale3D(FVector(TBToyPresentation::SizeScale * FMath::SmoothStep(0.f, 1.f, Next)));
		}
	}
	const float TargetAngle = IsToyFallen() ? 90.f : 0.f;
	FallenAngle = FMath::FInterpConstantTo(FallenAngle, TargetAngle, DeltaSeconds, 450.f);
	if (Carrier || IsPhysicsLocked()) FallenAngle = 0;
	ToyVisual->SetRelativeRotation(TBToyPresentation::FallRotation(ToyVisual->GetChildActor(), FallenAngle));
	TBToyPresentation::Animate(ToyVisual->GetChildActor(), GetVelocity().Size2D(), IsMovementLocked() || FallenAngle > .01f);
	if (FallenAngle <= .01f) FallenSupport = {};
	if (Carrier)
	{
		TBToyPresentation::Grip(ToyVisual, Carrier, GripCache);
	}
	const auto* Movement = GetCharacterMovement();
	const bool bFrozenOnFloor = IsGazeFrozen() && Movement->CurrentFloor.IsWalkableFloor() &&
	    Movement->CurrentFloor.GetDistanceToFloor() <= UCharacterMovementComponent::MAX_FLOOR_DIST;
	if (!Carrier && (Movement->IsMovingOnGround() || bFrozenOnFloor))
	{
		const float FloorZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() -
		    GetCharacterMovement()->CurrentFloor.FloorDist;
		if (FallenAngle > .01f) TBToyPresentation::GroundFallen(ToyVisual, FloorZ, FallenSupport);
		else TBToyPresentation::Ground(ToyVisual, FloorZ);
	}
}

void ATBToyCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBToyCharacter, SelectedToyIndex);
}
