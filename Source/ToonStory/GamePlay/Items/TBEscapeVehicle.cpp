#include "GamePlay/Items/TBEscapeVehicle.h"
#include "GamePlay/Items/TBGardenDrive.h"
#include "GamePlay/Items/TBEscapeVehicleMovement.h"
#include "Character/TBCharacter.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Data/TBEscapeVehicleData.h"
#include "GamePlay/TBRuleMath.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ATBEscapeVehicle::ATBEscapeVehicle()
{
	PrimaryActorTick.bCanEverTick = true;
	bAlwaysRelevant = true;
	SetReplicateMovement(true);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Lamp(TEXT("/Game/Items/EscapeVehicle/M_IgnitionLens"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Ignition(TEXT("/Game/Audio/SE/rc_ignition"));
	static ConstructorHelpers::FObjectFinder<USoundBase> ToyIgnition(TEXT("/Game/Audio/SE/rc_ignition_toy"));
	LensPlane = Plane.Object;
	LensMaterial = Lamp.Object;
	IgnitionSound = Ignition.Object;
	ToyIgnitionSound = ToyIgnition.Object;
	Collision = CreateDefaultSubobject<UBoxComponent>(TEXT("VehicleCollision"));
	Collision->SetBoxExtent(FVector(55.f, 40.f, 20.f));
	Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	BoardingArea = CreateDefaultSubobject<UBoxComponent>(TEXT("BoardingArea"));
	BoardingArea->SetupAttachment(Collision);
	BoardingArea->SetBoxExtent(FVector(65.f, 50.f, 35.f));
	BoardingArea->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BoardingArea->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(Collision);
	VehicleMovement = CreateDefaultSubobject<UTBEscapeVehicleMovement>(TEXT("VehicleMovement"));
	VehicleMovement->SetUpdatedComponent(Collision);
	Root->SetupAttachment(Collision);
	Mesh->SetupAttachment(Collision);
	InteractionPoint->SetupAttachment(Collision);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CarModel(TEXT("/Game/ToyWorld/Meshes/SM_ToyCar_01.SM_ToyCar_01"));
	if (CarModel.Succeeded())
	{
		Mesh->SetStaticMesh(CarModel.Object);
		// 玩具モデルの前方を +X に合わせ、走行判定の長さと底面に揃える。
		const FBox Bounds = CarModel.Object->GetBoundingBox();
		const FVector Extent = Collision->GetUnscaledBoxExtent();
		const float Scale = Extent.X * 2.f / FMath::Max(1.f, float(Bounds.GetSize().Y));
		const FRotator Rotation(0, -90, 0);
		const FVector Center = Rotation.RotateVector(Bounds.GetCenter() * Scale);
		Mesh->SetRelativeRotation(Rotation);
		Mesh->SetRelativeScale3D(FVector(Scale));
		Mesh->SetRelativeLocation(FVector(-Center.X, -Center.Y, -Extent.Z - Bounds.Min.Z * Scale));
	}
	DisplayName = NSLOCTEXT("TBItems", "EscapeVehicle", "脱出用の車");
	Actions.Reset();
	FTBItemAction Action;
	Action.Id = TEXT("Board");
	Action.Label = NSLOCTEXT("TBItems", "BoardEscapeVehicle", "乗り込む");
	Action.AllowedTeams = ETBInteractionTeams::ToyOnly;
	Actions.Add(Action);
	VehicleData = TSoftObjectPtr<UTBEscapeVehicleData>(FSoftObjectPath(TEXT("/Game/Data/DA_EscapeVehicle.DA_EscapeVehicle")));
}

const UTBEscapeVehicleData& ATBEscapeVehicle::Data() const
{
	return LoadedData ? *LoadedData : *GetDefault<UTBEscapeVehicleData>();
}

void ATBEscapeVehicle::BeginPlay()
{
	Super::BeginPlay();
	LoadedData = VehicleData.LoadSynchronous();
	StartTransform = GetActorTransform();
	if (bOutdoorScale) OnRep_OutdoorScale();
	ParkedMeshLocation = Mesh->GetRelativeLocation();
	ShotCenter = GetActorTransform().InverseTransformPosition(Mesh->Bounds.Origin);
	BoardingArea->OnComponentBeginOverlap.AddDynamic(this, &ATBEscapeVehicle::OnBoardingOverlap);
	for (FTBItemAction& Action : Actions) Action.MaxDistance = FMath::Max(1.f, Data().InteractionDistance);
}

void ATBEscapeVehicle::OnBoardingOverlap(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	if (HasAuthority()) Board(Cast<ATBCharacter>(Other));
}

bool ATBEscapeVehicle::CanPerformAction_Implementation(const FTBInteractionContext& Context) const
{
	const auto* Match = TB::GS(GetWorld());
	return Match && Match->bEscapePhase && Context.InstigatorCharacter && !Context.InstigatorCharacter->EscapeVehicle;
}

bool ATBEscapeVehicle::PerformAction_Implementation(const FTBInteractionContext& Context)
{
	return Board(Context.InstigatorCharacter);
}

bool ATBEscapeVehicle::IsDriver(const ATBCharacter* Toy) const
{
	return Passengers.Num() > 0 && Passengers[0] == Toy;
}

bool ATBEscapeVehicle::Board(ATBCharacter* Toy)
{
	const auto* Match = TB::GS(GetWorld());
	if (!HasAuthority() || !IsValid(Toy) || !Match || Match->Phase != ETBPhase::Playing ||
	    Match->IsPreparing() || !Match->bEscapePhase || !Toy->TBPS() || Toy->TBPS()->Team != ETBTeam::Toy ||
	    Toy->TBPS()->ToyState != ETBToyState::Free || Toy->Carrier || Toy->EscapeVehicle) return false;
	// NPC は運転も降車もしない。最初に乗ると運転手の席がふさがり、誰も動かせなくなる。
	if (!Toy->IsPlayerControlled()) return false;
	Toy->ClearHeldInteraction();
	Toy->SetFrozen(false);
	Toy->TBPS()->SetGaze(ETBGazeState::None);
	Toy->EscapeVehicle = this;
	Passengers.Add(Toy);
	Toy->GetCharacterMovement()->StopMovementImmediately();
	Toy->GetCharacterMovement()->DisableMovement();
	Toy->SetActorEnableCollision(false);
	// The model car changes scale outside. Keep each rider at its own playable scale.
	Toy->GetRootComponent()->SetUsingAbsoluteScale(true);
	Toy->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
	Toy->SetActorRelativeLocation(FVector(0, 0, 25));
	Toy->SetActorHiddenInGame(true);
	Toy->ForceNetUpdate();
	ForceNetUpdate();
	return true;
}

bool ATBEscapeVehicle::FindExitSpot(ATBCharacter* Toy, FVector& Destination) const
{
	const auto* Capsule = Toy->GetCapsuleComponent();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, HalfHeight);
	const auto Channel = Capsule->GetCollisionObjectType();
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	FCollisionQueryParams Query(SCENE_QUERY_STAT(TBEscapeVehicleLeave), false, Toy);
	Query.AddIgnoredActor(this);
	const FBox Area = BoardingArea->Bounds.GetBox() + Collision->Bounds.GetBox();
	const FVector Seat = Area.GetCenter();
	const FVector Extent = Area.GetExtent();
	const double FloorZ = Collision->Bounds.GetBox().Min.Z;
	const double Step = Toy->GetCharacterMovement()->MaxStepHeight;
	const FVector Up = FVector::UpVector;
	const float Angles[] = {90.f, -90.f, 180.f, 0.f, 45.f, -45.f, 135.f, -135.f};
	for (const float Extra : {0.f, 2.f * Radius})
	{
		for (const float Angle : Angles)
		{
			const FVector Direction = FRotator(0, GetActorRotation().Yaw + Angle, 0).Vector();
			const double Clearance = FVector::DotProduct(Direction.GetAbs(), Extent) + Radius + 3. + Extra;
			FVector Probe = Seat + Direction * Clearance;
			Probe.Z = FloorZ + HalfHeight + Step + 2.;
			FHitResult Floor;
			if (!GetWorld()->SweepSingleByChannel(Floor, Probe, Probe - Up * (Step + 2. * HalfHeight + 4.),
				FQuat::Identity, Channel, Shape, Query, Responses) || Floor.bStartPenetrating ||
				!Toy->GetCharacterMovement()->IsWalkable(Floor)) continue;
			const FVector Standing = Floor.Location + Up * 2.;
			const FVector Start(Seat.X, Seat.Y, FMath::Max(Standing.Z, FloorZ + HalfHeight + 2.));
			if (GetWorld()->SweepTestByChannel(Start, Standing, FQuat::Identity, Channel, Shape, Query, Responses) ||
				GetWorld()->OverlapBlockingTestByChannel(Standing, FQuat::Identity, Channel, Shape, Query, Responses)) continue;
			Destination = Standing;
			return true;
		}
	}
	return false;
}

bool ATBEscapeVehicle::Leave(ATBCharacter* Toy)
{
	if (!HasAuthority() || !IsValid(Toy) || !Passengers.Contains(Toy)) return false;
	FVector Destination;
	return FindExitSpot(Toy, Destination) && LeaveAt(Toy, Destination);
}

bool ATBEscapeVehicle::LeaveAt(ATBCharacter* Toy, const FVector& Destination)
{
	if (!HasAuthority() || !IsValid(Toy) || !Passengers.Contains(Toy)) return false;
	const bool bWasDriver = IsDriver(Toy);
	Passengers.Remove(Toy);
	Toy->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Toy->GetRootComponent()->SetUsingAbsoluteScale(false);
	Toy->SetBase(static_cast<UPrimitiveComponent*>(nullptr));
	Toy->GetCharacterMovement()->StopMovementImmediately();
	Toy->SetActorLocation(Destination, false, nullptr, ETeleportType::TeleportPhysics);
	Toy->EscapeVehicle = nullptr;
	Toy->VehicleExitStarted = -1;
	Toy->SetActorHiddenInGame(false);
	Toy->SetActorEnableCollision(true);
	Toy->ApplyState();
	Toy->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	if (bWasDriver) DriveInput = FVector2D::ZeroVector;
	Toy->ForceNetUpdate();
	ForceNetUpdate();
	return true;
}

void ATBEscapeVehicle::SetDrivingInput(ATBCharacter* Toy, FVector2D Input)
{
	if (!HasAuthority() || !IsDriver(Toy) || Input.ContainsNaN()) return;
	DriveInput = Input.GetClampedToMaxSize(1.f);
	LastInputAt = GetWorld()->GetTimeSeconds();
}

void ATBEscapeVehicle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0) return;
	const auto* Match = TB::GS(GetWorld());
	if (GetNetMode() != NM_DedicatedServer) UpdateIgnitionEffects(Match);
	if (ResultStart >= 0)
	{
		// 壁を抜けてもカメラの前を通れるよう、当たり判定なしで線の上を進める。
		// 参加側も同じ式で動かし、届いた位置の同期を毎フレーム上書きしてカメラと暗転の時刻に合わせる。
		const double Elapsed = Match ? Match->GetServerWorldTimeSeconds() - ResultStart : ResultCover;
		if (Match && Match->ResultGarden)
		{
			ApplyGardenPose(Match->ResultGarden->RoadPose(Elapsed));
			return;
		}
		const float Alpha = TBRuleMath::ResultCarProgress(float(Elapsed), ResultCover);
		SetActorLocation(FMath::Lerp(ResultFrom, ResultTo, Alpha), false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}
	if (!HasAuthority()) return;
	if (Match && Match->bEscapePhase && Match->Phase == ETBPhase::Playing)
	{
		TArray<AActor*> Overlapping;
		BoardingArea->GetOverlappingActors(Overlapping, ATBCharacter::StaticClass());
		for (AActor* Actor : Overlapping) Board(Cast<ATBCharacter>(Actor));
	}
	for (int32 I = Passengers.Num() - 1; I >= 0; --I)
		if (!IsValid(Passengers[I])) Passengers.RemoveAt(I);
	if (!TB::Playing(GetWorld()) || Passengers.IsEmpty() || GetWorld()->GetTimeSeconds() - LastInputAt > .3)
		DriveInput = FVector2D::ZeroVector;
	const float Dt = FMath::Min(DeltaSeconds, .1f);
	const FRotator Rotation = GetActorRotation() + FRotator(0, DriveInput.X * FMath::Max(0.f, Data().TurnSpeed) * Dt, 0);
	const FVector Delta = Rotation.Vector() * DriveInput.Y * FMath::Max(0.f, Data().DriveSpeed) * Dt;
	VehicleMovement->Advance(Delta, Rotation, Dt);
}

void ATBEscapeVehicle::StartResultDrive(const FVector& To, double StartTime, float CoverSeconds)
{
	if (!HasAuthority()) return;
	DriveInput = FVector2D::ZeroVector;
	VehicleMovement->ResetMotion();
	ResultFrom = GetActorLocation();
	ResultTo = FVector(To.X, To.Y, ResultFrom.Z);
	if (const auto* State = TB::GS(GetWorld()); State && State->ResultGarden)
	{
		EnterOutdoorScale();
		ApplyGardenPose(State->ResultGarden->RoadPose(0.f));
	}
	else
	{
		const FVector Heading = (ResultTo - ResultFrom).GetSafeNormal2D();
		if (!Heading.IsNearlyZero()) SetActorRotation(Heading.Rotation());
	}
	ResultStart = StartTime;
	ResultCover = CoverSeconds;
	ForceNetUpdate();
}

void ATBEscapeVehicle::OnRep_OutdoorScale()
{
	if (!HasActorBegunPlay() && !IsActorBeginningPlay()) return;
	constexpr double OutdoorLengthCm = 27.5;
	const UStaticMesh* Model = Mesh->GetStaticMesh();
	const double ModelLength = Model ? (Model->GetBoundingBox().GetSize() * Mesh->GetRelativeScale3D().GetAbs()).GetMax()
	                                 : 2. * Collision->GetUnscaledBoxExtent().X;
	SetActorScale3D(bOutdoorScale ? FVector(OutdoorLengthCm / FMath::Max(1., ModelLength)) : StartTransform.GetScale3D());
}

void ATBEscapeVehicle::EnterOutdoorScale()
{
	if (bOutdoorScale) return;
	bOutdoorScale = true;
	OnRep_OutdoorScale();
	ForceNetUpdate();
}

void ATBEscapeVehicle::ApplyGardenPose(const FTransform& Pose)
{
	const FVector Center = Pose.GetLocation() + FVector::UpVector * Collision->GetScaledBoxExtent().Z;
	SetActorLocationAndRotation(Center, Pose.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
}

void ATBEscapeVehicle::ParkForResults(const FTransform& Where, bool bReleasePassengers)
{
	if (!HasAuthority()) return;
	ResultStart = -1;
	if (const auto* State = TB::GS(GetWorld()); State && State->ResultGarden) EnterOutdoorScale();
	// 床の高さに、車の当たり判定の半分だけ浮かせて置く。
	const FVector Ground = Where.GetLocation() + FVector(0, 0, Collision->GetScaledBoxExtent().Z);
	SetActorLocationAndRotation(Ground, Where.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
	if (bReleasePassengers) ReleasePassengers();
	DriveInput = FVector2D::ZeroVector;
	VehicleMovement->ResetMotion();
	ForceNetUpdate();
}

void ATBEscapeVehicle::ResetRound()
{
	if (!HasAuthority()) return;
	ResultStart = -1;
	ReleasePassengers();
	bOutdoorScale = false;
	SetActorTransform(StartTransform, false, nullptr, ETeleportType::TeleportPhysics);
	DriveInput = FVector2D::ZeroVector;
	LastInputAt = 0;
	VehicleMovement->ResetMotion();
	ForceNetUpdate();
}

void ATBEscapeVehicle::EndPlay(const EEndPlayReason::Type Reason)
{
	StopIgnitionEffects();
	if (HasAuthority()) ReleasePassengers();
	Super::EndPlay(Reason);
}

void ATBEscapeVehicle::ReleasePassengers()
{
	while (!Passengers.IsEmpty())
	{
		if (ATBCharacter* Toy = Passengers.Last(); IsValid(Toy))
		{
			if (!Leave(Toy))
			{
				Passengers.Pop();
				Toy->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
				Toy->GetRootComponent()->SetUsingAbsoluteScale(false);
				Toy->VehicleExitStarted = -1;
				Toy->SetActorHiddenInGame(false);
				Toy->SetActorEnableCollision(true);
				// Restoring collision inside the boarding area can trigger a synchronous overlap.
				Toy->EscapeVehicle = nullptr;
				Toy->ApplyState();
				Toy->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
				Toy->ForceNetUpdate();
			}
		}
		else Passengers.Pop();
	}
}

void ATBEscapeVehicle::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBEscapeVehicle, Passengers);
	DOREPLIFETIME(ATBEscapeVehicle, ResultFrom);
	DOREPLIFETIME(ATBEscapeVehicle, ResultTo);
	DOREPLIFETIME(ATBEscapeVehicle, ResultStart);
	DOREPLIFETIME(ATBEscapeVehicle, ResultCover);
	DOREPLIFETIME(ATBEscapeVehicle, bOutdoorScale);
}
