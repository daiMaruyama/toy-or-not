#include "GamePlay/TBBookCamera.h"
#include "Data/TBCinematicShots.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ATBBookCamera::ATBBookCamera()
{
	bReplicates = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Binding(TEXT("/Game/UI/Endings/PictureBook/Live/M_BookSurface"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> Pages(TEXT("/Game/UI/Endings/PictureBook/Live/T_Spread"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> PagesEN(TEXT("/Game/UI/Endings/PictureBook/Live/T_SpreadEN"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> CoverArt(TEXT("/Game/UI/Endings/PictureBook/Live/T_ClothCover"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> CoverArtEN(TEXT("/Game/UI/Endings/PictureBook/Live/T_ClothCoverEN"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> Grain(TEXT("/Game/UI/Endings/PictureBook/Live/T_Oak"));
	Surface = Binding.Object; Paper = Pages.Object; PaperEN = PagesEN.Object;
	Cloth = CoverArt.Object; ClothEN = CoverArtEN.Object; Oak = Grain.Object;
	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Spine"));
	Hinge->SetupAttachment(GetRootComponent());
	Hinge->SetRelativeLocation(FVector(0,0,2.4));
	auto Part = [&](const TCHAR* Name, USceneComponent* Parent, FVector At, FVector Size, bool Flat = false)
	{
		auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(Parent);
		Mesh->SetStaticMesh(Flat ? Plane.Object : Cube.Object);
		Mesh->SetRelativeLocation(At);
		Mesh->SetRelativeScale3D(Size / 100.);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetOnlyOwnerSee(true);
		Mesh->SetLightingChannels(false,true,false);
		Mesh->SetMaterial(0, Surface);
		return Mesh;
	};
	auto* Root = GetRootComponent();
	Table = Part(TEXT("OakTable"),Root,{0,0,-.15},{117,125,1},true);
	Part(TEXT("BackBoard"),Root,{0,8.4,.44},{23,16.8,.86});
	Part(TEXT("FrontBoard"),Hinge,{0,-8.4,-1.96},{23,16.8,.86});
	Part(TEXT("RightSignatures"),Root,{0,8.1,1.61},{22.2,16.1,1.49});
	Part(TEXT("LeftSignatures"),Hinge,{0,-8.1,-.79},{22.2,16.1,1.49});
	RightPage = Part(TEXT("RightPrint"),Root,{0,8.1,2.38},{22.15,16.1,1},true);
	LeftPage = Part(TEXT("LeftPrint"),Hinge,{0,-8.1,-.02},{22.15,16.1,1},true);
	Cover = Part(TEXT("CoverArt"),Hinge,{0,-8.4,-2.41},{22.9,16.7,1},true);
	Cover->SetRelativeRotation(FRotator(0,0,180));
	Part(TEXT("Ribbon"),Root,{-11.5,3.1,.3},{6.2,1.15,.08})->SetRelativeRotation(FRotator(0,-8,0));
	Part(TEXT("Pencil"),Root,{3.2,21.5,.4},{14,.7,.75})->SetRelativeRotation(FRotator(0,17,0));
	auto* Key = CreateDefaultSubobject<UPointLightComponent>(TEXT("ReadingLamp"));
	Key->SetupAttachment(Root); Key->SetRelativeLocation({-28,-38,60});
	Key->SetIntensityUnits(ELightUnits::Candelas); Key->SetIntensity(8);
	Key->SetAttenuationRadius(320); Key->SetSourceRadius(5); Key->SetLightingChannels(false,true,false);
	auto* Cam = GetCameraComponent(); Cam->SetFieldOfView(42); Cam->bConstrainAspectRatio = true;
	auto& PP = Cam->PostProcessSettings;
	PP.bOverride_AutoExposureMethod = true; PP.AutoExposureMethod = AEM_Manual;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true; PP.AutoExposureApplyPhysicalCameraExposure = false;
	PP.bOverride_AutoExposureBias = true; PP.AutoExposureBias = -1.8f;
	PP.bOverride_DynamicGlobalIlluminationMethod = true; PP.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
	PP.bOverride_ReflectionMethod = true; PP.ReflectionMethod = EReflectionMethod::None;
	PP.bOverride_MotionBlurAmount = true; PP.MotionBlurAmount = 0;
}

void ATBBookCamera::Print(UTexture2D* Photograph, bool English)
{
	if (!Surface || !Photograph) return;
	TInlineComponentArray<UStaticMeshComponent*> Parts(this);
	for (auto* Part : Parts)
	{
		auto* Ink = Part->CreateDynamicMaterialInstance(0, Surface);
		if (!Ink) continue;
		if (Part == LeftPage || Part == RightPage)
		{
			Ink->SetTextureParameterValue(TEXT("Surface"), English ? PaperEN : Paper);
			Ink->SetTextureParameterValue(TEXT("PlayerView"),Photograph);
			const float Aspect = float(Photograph->GetSizeX()) / FMath::Max(1,Photograph->GetSizeY());
			const float PrintAspect = (16.1f*2*696/800) / (22.15f*732/1080);
			Ink->SetVectorParameterValue(TEXT("Page"),FLinearColor(1,Part==RightPage ? 1.f : 0.f,
			    FMath::Min(1.f,PrintAspect/Aspect),FMath::Min(1.f,Aspect/PrintAspect)));
		}
		else if (Part == Cover || Part == Table)
			Ink->SetTextureParameterValue(TEXT("Surface"),Part == Table ? Oak : (English ? ClothEN : Cloth));
		else
		{
			FLinearColor Dye(.75f,.66f,.50f);
			if (Part->GetFName() == TEXT("FrontBoard") || Part->GetFName() == TEXT("BackBoard")) Dye = FLinearColor(.035f,.095f,.067f);
			else if (Part->GetFName() == TEXT("Ribbon")) Dye = FLinearColor(.34f,.026f,.024f);
			else if (Part->GetFName() == TEXT("Pencil")) Dye = FLinearColor(.68f,.32f,.03f);
			Ink->SetVectorParameterValue(TEXT("Tint"),Dye);
		}
	}
}

UMaterialInstanceDynamic* ATBBookCamera::PrintedPage() const
{
	return Cast<UMaterialInstanceDynamic>(LeftPage->GetMaterial(0));
}

void ATBBookCamera::Pose(float Seconds)
{
	using namespace TB::BookShot;
	const float Closed = FMath::SmoothStep(TurnStart,TurnEnd,Seconds);
	Hinge->SetRelativeRotation(FRotator(0,0,179.8f * Closed));
	const FVector Focus(0,8.f*Closed,2.f);
	const FVector Eye = Focus + FVector(-29,-3,54);
	GetCameraComponent()->SetRelativeLocationAndRotation(Eye,(Focus-Eye).Rotation());
}
