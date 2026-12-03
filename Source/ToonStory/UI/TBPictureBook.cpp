// Copyright (c) 2026 Mamodou. All Rights Reserved.
#include "UI/TBHUD.h"
#include "Core/TBGameState.h"
#include "GamePlay/TBBookCamera.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "UI/TBUIText.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "SceneView.h"
#include "UnrealClient.h"
#include "UObject/ConstructorHelpers.h"

ATBHUD::ATBHUD()
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> DefaultPhoto(TEXT("/Game/UI/Endings/PictureBook/T_DefaultBookPhoto"));
	DefaultBookPhoto = DefaultPhoto.Object;
}

// A failed read still selects a page for this result. Never read a later frame containing the book itself.
void ATBHUD::SelectBookPhoto(double StartTime, FRenderTarget* Target, FIntRect View)
{
	if (BookPhotoStartTime == StartTime) return;
	BookPhotoStartTime = StartTime;
	if (BookCamera.IsValid()) BookCamera->Destroy();
	BookCamera.Reset();
	BookPicture = DefaultBookPhoto;
	if (!Target || View.Width() <= 0 || View.Height() <= 0) return;
	const FIntPoint Size = Target->GetSizeXY();
	if (View.Min.X < 0 || View.Min.Y < 0 || View.Max.X > Size.X || View.Max.Y > Size.Y) return;

	TArray<FColor> Pixels;
	if (!Target->ReadPixels(Pixels, FReadSurfaceDataFlags(), View) || Pixels.Num() != View.Area()) return;
	const int32 Width = FMath::Min(View.Width(), 2560);
	const int32 Height = FMath::Max(1, FMath::RoundToInt(double(Width) * View.Height() / View.Width()));
	if (Width != View.Width())
	{
		TArray<FColor> Scaled;
		FImageUtils::ImageResize(View.Width(), View.Height(), Pixels, Width, Height, Scaled, true);
		Pixels = MoveTemp(Scaled);
	}
	if (auto* Photo = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8, NAME_None,
	    MakeArrayView(reinterpret_cast<const uint8*>(Pixels.GetData()), Pixels.Num() * sizeof(FColor))))
		BookPicture = Photo;
}

void ATBHUD::DrawPictureBook(const ATBGameState& State)
{
	if (Canvas->ClipX < 1 || Canvas->ClipY < 1) return;
	auto* PC = GetOwningPlayerController();
	// Capture the last playable frame before changing this local player's view target.
	if (BookPhotoStartTime != State.ResultStartTime)
		SelectBookPhoto(State.ResultStartTime, Canvas->Canvas ? Canvas->Canvas->GetRenderTarget() : nullptr,
		    Canvas->SceneView ? Canvas->SceneView->UnscaledViewRect : FIntRect(0,0,0,0));
	if (!BookCamera.IsValid())
	{
		const int32 Slot = GetGameInstance()->GetLocalPlayers().IndexOfByKey(PC->GetLocalPlayer());
		const FVector TableLocation(1000.*Slot,0,75000.);
		BookCamera = GetWorld()->SpawnActor<ATBBookCamera>(TableLocation,FRotator::ZeroRotator);
		if (BookCamera.IsValid()) BookCamera->Print(BookPicture, TBText::GetLanguage() == TEXT("en"));
	}
	if (BookCamera.IsValid())
	{
		BookCamera->Pose(State.ResultElapsed());
		if (PC->GetViewTarget()!=BookCamera.Get()) PC->SetViewTarget(BookCamera.Get());
	}
}

void ATBHUD::ClearPictureBook()
{
	if (BookPhotoStartTime < 0.) return;
	if (BookCamera.IsValid()) BookCamera->Destroy();
	BookCamera.Reset();
	BookPicture = nullptr;
	BookPhotoStartTime = -1.;
}

void ATBHUD::EndPlay(const EEndPlayReason::Type Reason)
{
	ClearPictureBook();
	Super::EndPlay(Reason);
}
