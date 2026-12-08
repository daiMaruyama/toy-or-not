// Copyright (c) 2026 Mamodou. All Rights Reserved.
#include "UI/TBHUD.h"
#include "Core/TBGameState.h"
#include "Data/TBCinematicShots.h"
#include "Audio/TBAudioSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "GamePlay/TBBookCamera.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "UI/TBUIText.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "ScreenPass.h"
#include "RHIStaticStates.h"
#include "SceneView.h"
#include "UnrealClient.h"
#include "UObject/ConstructorHelpers.h"

ATBHUD::ATBHUD()
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> DefaultPhoto(TEXT("/Game/UI/Endings/PictureBook/T_DefaultBookPhoto"));
	DefaultBookPhoto = DefaultPhoto.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> Shutter(TEXT("/Game/Audio/SE/S_BookShutter"));
	BookShutterSound = Shutter.Object;
}

// Crop the last playable frame on the GPU. The page samples the copy directly.
static UTextureRenderTarget2D* CaptureBookView(FRenderTarget* Target, FIntRect View,
    const TSharedRef<TAtomic<bool>, ESPMode::ThreadSafe>& Copied)
{
	if (!Target || View.IsEmpty() || View.Min.X < 0 || View.Min.Y < 0 ||
	    View.Max.X > Target->GetSizeXY().X || View.Max.Y > Target->GetSizeXY().Y) return nullptr;
	const int32 Width = FMath::Min(View.Width(), 2560);
	const FIntPoint Size(Width, FMath::Max(1, FMath::RoundToInt(double(Width) * View.Height() / View.Width())));
	auto* Photo = NewObject<UTextureRenderTarget2D>();
	Photo->InitCustomFormat(Size.X, Size.Y, PF_B8G8R8A8, false);
	// Consume the deferred clear before writing this one-shot texture.
	Photo->UpdateResourceImmediate(false);
	auto* Output = Photo->GameThread_GetRenderTargetResource();
	ENQUEUE_RENDER_COMMAND(CopyPictureBookPhoto)(
	    [Target, Output, View, Size, Copied](FRHICommandListImmediate& Cmd)
	    {
		    const FTextureRHIRef Source = Target->GetShaderResourceTexture();
		    const FTextureRHIRef Dest = Output->GetRenderTargetTexture();
		    if (!Source || !Dest || View.Max.X > int32(Source->GetSizeX()) || View.Max.Y > int32(Source->GetSizeY())) return;
		    FRDGBuilder Graph(Cmd);
		    auto* Input = Graph.RegisterExternalTexture(CreateRenderTarget(Source, TEXT("BookViewport")));
		    auto* Page = Graph.RegisterExternalTexture(CreateRenderTarget(Dest, TEXT("BookPhoto")));
		    // A window backbuffer can be copy-only. Its sampled copy retains the original pixel format.
		    FIntPoint Origin = View.Min;
		    if (!EnumHasAnyFlags(Input->Desc.Flags, TexCreate_ShaderResource))
		    {
			    auto Desc = FRDGTextureDesc::Create2D(View.Size(), Input->Desc.Format, FClearValueBinding::None,
			        TexCreate_ShaderResource | (Input->Desc.Flags & TexCreate_SRGB));
			    auto* Sample = Graph.CreateTexture(Desc, TEXT("BookViewportRegion"));
			    AddCopyTexturePass(Graph, Input, Sample, View.Min, FIntPoint::ZeroValue, View.Size());
			    Input = Sample;
			    Origin = FIntPoint::ZeroValue;
		    }
		    // Non-sRGB backbuffers already contain display-encoded pixels. Preserve them when resampling.
		    auto* DrawTarget = Page;
		    if (!EnumHasAnyFlags(Input->Desc.Flags, TexCreate_SRGB) && EnumHasAnyFlags(Page->Desc.Flags, TexCreate_SRGB))
		    {
			    auto Desc = Page->Desc;
			    Desc.Flags = TexCreate_RenderTargetable | TexCreate_ShaderResource;
			    DrawTarget = Graph.CreateTexture(Desc, TEXT("BookPhotoEncoded"));
		    }
		    AddDrawTexturePass(Graph, FScreenPassViewInfo(), Input, DrawTarget, Origin, View.Size(),
		        FIntPoint::ZeroValue, Size, TStaticSamplerState<SF_Bilinear>::GetRHI());
		    if (DrawTarget != Page) AddCopyTexturePass(Graph, DrawTarget, Page);
		    Graph.SetTextureAccessFinal(Page, ERHIAccess::SRVMask);
		    Graph.Execute();
		    Copied->Store(true);
	    });
	return Photo;
}

// A failed read still selects a page for this result. Never read a later frame containing the book itself.
void ATBHUD::SelectBookPhoto(double StartTime, FRenderTarget* Target, FIntRect View)
{
	if (BookPhotoStartTime == StartTime) return;
	BookPhotoStartTime = StartTime;
	BookShutterAt = -1.f;
	if (BookCamera.IsValid()) BookCamera->Destroy();
	BookCamera.Reset();
	BookPicture = DefaultBookPhoto;
	PhotoCopied = MakeShared<TAtomic<bool>, ESPMode::ThreadSafe>(false);
	PendingBookPhoto = CaptureBookView(Target, View, PhotoCopied.ToSharedRef());
}

void ATBHUD::DrawPictureBook(const ATBGameState& State)
{
	using namespace TB::BookShot;
	if (Canvas->ClipX < 1 || Canvas->ClipY < 1) return;
	auto* PC = GetOwningPlayerController();
	const float Seconds = State.ResultElapsed();
	if (Seconds >= ATBGameState::BookSeconds())
	{
		if (!BookCamera.IsValid() || !BookCamera->IsFramingRoom()) ClearPictureBook();
		return;
	}
	if (Seconds < ShutterTime) return;
	// Capture the last playable frame before changing this local player's view target.
	if (BookPhotoStartTime != State.ResultStartTime)
		SelectBookPhoto(State.ResultStartTime, Canvas->Canvas ? Canvas->Canvas->GetRenderTarget() : nullptr,
		    Canvas->SceneView ? Canvas->SceneView->UnscaledViewRect : FIntRect(0,0,0,0));
	if (BookShutterAt < 0.f)
	{
		// A delayed result packet can still show a complete flash while the spread is open.
		const bool bCanTakePhoto = Seconds + FlashRise + FlashHold + FlashFall < TB::PresentationData().BookTiming.OpenSeconds;
		BookShutterAt = bCanTakePhoto && Seconds >= ShutterTime + FlashRise ? Seconds : ShutterTime;
		if (bCanTakePhoto && BookShutterSound && PC->IsPrimaryPlayer())
		{
			const auto* Audio = GetGameInstance()->GetSubsystem<UTBAudioSubsystem>();
			const float Volume = Audio ? Audio->GetMasterVolume() * Audio->GetEffectsVolume() : 1.f;
			UGameplayStatics::PlaySound2D(this, BookShutterSound, Volume);
		}
	}
	if (PendingBookPhoto && PhotoCopied->Load())
	{
		BookPicture = PendingBookPhoto;
		PendingBookPhoto = nullptr;
		if (BookCamera.IsValid()) BookCamera->Print(BookPicture, TBText::GetLanguage() == TEXT("en"));
	}
	if (!BookCamera.IsValid() && TB::PresentationData().BookCameraClass)
	{
		const int32 Slot = GetGameInstance()->GetLocalPlayers().IndexOfByKey(PC->GetLocalPlayer());
		const FVector TableLocation(1000.*Slot,0,75000.);
		BookCamera = GetWorld()->SpawnActor<ATBBookCamera>(TB::PresentationData().BookCameraClass, TableLocation, FRotator::ZeroRotator);
		if (BookCamera.IsValid())
		{
			if (const auto* Room = FindRoom(GetWorld())) BookCamera->PlaceOnTable(*Room);
			BookCamera->Print(BookPicture, TBText::GetLanguage() == TEXT("en"));
		}
	}
	const float ExposureTime = Seconds - BookShutterAt;
	if (BookCamera.IsValid() && ExposureTime >= FlashRise)
	{
		BookCamera->Pose(Seconds);
		if (PC->GetViewTarget()!=BookCamera.Get()) PC->SetViewTarget(BookCamera.Get());
	}
	const float Flash = FlashOpacity(ExposureTime);
	if (Flash > 0.f) DrawRect(FLinearColor(1.f, .98f, .95f, Flash), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
}

void ATBHUD::ClearPictureBook()
{
	if (BookPhotoStartTime < 0.) return;
	if (BookCamera.IsValid()) BookCamera->Destroy();
	BookCamera.Reset();
	BookPicture = nullptr;
	PendingBookPhoto = nullptr;
	PhotoCopied.Reset();
	BookPhotoStartTime = -1.;
}

void ATBHUD::EndPlay(const EEndPlayReason::Type Reason)
{
	ClearPictureBook();
	Super::EndPlay(Reason);
}
