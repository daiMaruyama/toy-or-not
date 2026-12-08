#include "GamePlay/TBBookCamera.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBGameState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Data/TBCinematicShots.h"
#include "Core/TBLobbySettings.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"

const FTBBookRoom* TB::BookShot::FindRoom(const UWorld* World)
{
	const auto* Stage = TB::PresentationData().StageFraming.Find(TBLobbySettings::StageIndex(World));
	return Stage ? &Stage->Book : nullptr;
}

ATBBookCamera::ATBBookCamera()
{
	bReplicates = false;
	auto* Cam = GetCameraComponent(); Cam->SetFieldOfView(TB::BookShot::BookFOV); Cam->bConstrainAspectRatio = true;
	auto& PP = Cam->PostProcessSettings;
	PP.bOverride_AutoExposureMethod = true; PP.AutoExposureMethod = AEM_Manual;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true; PP.AutoExposureApplyPhysicalCameraExposure = false;
	PP.bOverride_AutoExposureBias = true; PP.AutoExposureBias = -1.8f;
	PP.bOverride_DynamicGlobalIlluminationMethod = true; PP.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
	PP.bOverride_ReflectionMethod = true; PP.ReflectionMethod = EReflectionMethod::None;
	PP.bOverride_MotionBlurAmount = true; PP.MotionBlurAmount = 0;
}

// The Blueprint owns the furniture and its materials. Tags identify the moving and printed parts.
void ATBBookCamera::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	Hinge = FindComponentByTag<USceneComponent>(TEXT("BookSpine"));
	LeftPage = FindComponentByTag<UStaticMeshComponent>(TEXT("BookLeft"));
	RightPage = FindComponentByTag<UStaticMeshComponent>(TEXT("BookRight"));
	Cover = FindComponentByTag<UStaticMeshComponent>(TEXT("BookCover"));
	Table = FindComponentByTag<UStaticMeshComponent>(TEXT("BookTable"));
}

void ATBBookCamera::Print(UTexture* Photograph, bool English)
{
	if (!Photograph || !LeftPage || !RightPage || !Cover) return;
	const float Aspect = Photograph->GetSurfaceWidth() / FMath::Max(1.f, Photograph->GetSurfaceHeight());
	const float PrintAspect = (16.1f * 2 * 696 / 800) / (22.15f * 732 / 1080);
	for (auto* Page : {LeftPage.Get(), RightPage.Get()})
	{
		auto* Ink = Page->CreateDynamicMaterialInstance(0);
		if (!Ink) continue;
		Ink->SetTextureParameterValue(TEXT("Surface"), English ? PaperEN : Paper);
		Ink->SetTextureParameterValue(TEXT("PlayerView"), Photograph);
		Ink->SetVectorParameterValue(TEXT("Page"), FLinearColor(1, Page == RightPage ? 1.f : 0.f,
			FMath::Min(1.f, PrintAspect / Aspect), FMath::Min(1.f, Aspect / PrintAspect)));
	}
	if (auto* Ink = Cover->CreateDynamicMaterialInstance(0))
		Ink->SetTextureParameterValue(TEXT("Surface"), English ? ClothEN : Cloth);
}

UMaterialInstanceDynamic* ATBBookCamera::PrintedPage() const
{
	return LeftPage ? Cast<UMaterialInstanceDynamic>(LeftPage->GetMaterial(0)) : nullptr;
}

void ATBBookCamera::Pose(float Seconds)
{
	using namespace TB::BookShot;
	if (bFramingRoom) return;
	const auto& Timing = TB::PresentationData().BookTiming;
	const float Closed = FMath::SmoothStep(Timing.OpenSeconds, Timing.TurnEnd(), Seconds);
	if (Hinge) Hinge->SetRelativeRotation(FRotator(0,0,179.8f * Closed));
	const FVector Focus(0,8.f*Closed,2.f);
	const FVector CloseEye = Focus + FVector(-29,-3,54);
	const float Pull = FMath::SmoothStep(Timing.PullStart(), Timing.Duration(), Seconds);
	auto* Camera = GetCameraComponent();
	if (!StageRoom || Seconds <= Timing.PullStart())
	{
		const FVector Eye = FMath::Lerp(CloseEye, Focus + FVector(-48,-4,69), Pull);
		Camera->SetRelativeLocationAndRotation(Eye, (Focus-Eye).Rotation());
		return;
	}

	// Back away along the cover's sightline before tilting up toward the winners.
	const FTransform& TablePose = GetActorTransform();
	const FVector Start = TablePose.TransformPosition(CloseEye);
	const FVector Bend = TablePose.TransformPosition(Focus + FVector(-65,-5,100));
	const FVector End = StageRoom->FreeView().GetLocation();
	const FVector Eye = FMath::Lerp(FMath::Lerp(Start, Bend, Pull), FMath::Lerp(Bend, End, Pull), Pull);
	const FVector Aim = FMath::Lerp(TablePose.TransformPosition(Focus), StageRoom->FreeAim(), Pull * Pull);
	Camera->SetWorldLocationAndRotation(Eye, (Aim-Eye).Rotation());
	Camera->SetFieldOfView(FMath::Lerp(BookFOV, FreeFOV, Pull));
	bFramingRoom = Seconds >= Timing.Duration();
}

void ATBBookCamera::PlaceOnTable(const FTBBookRoom& Room)
{
	StageRoom = Room;
	SetActorTransform(Room.TablePose());
	if (Table) Table->SetVisibility(false);
	if (auto* Lamp = FindComponentByClass<UPointLightComponent>()) Lamp->SetVisibility(false);
	TInlineComponentArray<UStaticMeshComponent*> Parts(this);
	for (auto* Part : Parts) Part->SetLightingChannels(true, false, false);
	GetCameraComponent()->PostProcessBlendWeight = 0.f;
}

bool ATBBookCamera::HoldFinalView(APlayerController& Player, TWeakObjectPtr<ACameraActor>& Camera)
{
	if (Camera.IsValid() && Player.GetViewTarget() == Camera.Get()) return true;
	if (const auto* Room = TB::BookShot::FindRoom(Player.GetWorld()))
	{
		if (auto* Book = Cast<ATBBookCamera>(Player.GetViewTarget()))
		{
			Book->Pose(ATBGameState::BookSeconds());
			Camera = Book;
		}
		else
		{
			// Also frame the winners if a spectator joins after the book has closed.
			if (!Camera.IsValid()) Camera = Player.GetWorld()->SpawnActor<ACameraActor>();
			if (!Camera.IsValid()) return false;
			Camera->SetActorTransform(Room->FreeView());
			Camera->GetCameraComponent()->SetFieldOfView(TB::BookShot::FreeFOV);
			Player.SetViewTarget(Camera.Get());
		}
		Player.SetControlRotation(FRotator(0, Room->Yaw + 180.f, 0));
		return true;
	}
	return false;
}

float TB::BookShot::MovementYaw(const APawn& Pawn)
{
	// The winner can face the audience while moving across the fixed book shot.
	const auto* Match = TB::GS(Pawn.GetWorld());
	const auto* PC = Cast<APlayerController>(Pawn.GetController());
	if (Match && Match->Phase == ETBPhase::Results && Match->ResultStyle == ETBResultStyle::PictureBook &&
	    PC && PC->GetViewTarget() != &Pawn && PC->PlayerCameraManager)
		return PC->PlayerCameraManager->GetCameraRotation().Yaw;
	return Pawn.GetControlRotation().Yaw;
}
