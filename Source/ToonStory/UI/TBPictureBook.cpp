// Copyright (c) 2026 Mamodou. All Rights Reserved.
#include "UI/TBHUD.h"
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
	static ConstructorHelpers::FObjectFinder<UTexture2D> FreeTime(TEXT("/Game/UI/Endings/TidyRoom/T_TidyFreeTime"));
	TidyFreeTime = FreeTime.Object;
}

void ATBHUD::DrawPictureBook(float Elapsed)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	if (W < 1 || H < 1) return;
	if (!BookPicture && Canvas->Canvas && Canvas->SceneView)
	{
		// Read once, before drawing the HUD, so the printed page preserves the player's lighting and camera.
		const FIntRect View = Canvas->SceneView->UnscaledViewRect;
		FRenderTarget* Target = Canvas->Canvas->GetRenderTarget();
		TArray<FColor> Pixels;
		if (Target && View.Width() > 0 && View.Height() > 0 && Target->ReadPixels(Pixels, FReadSurfaceDataFlags(), View) && Pixels.Num() == View.Area())
		{
			const int32 Width = FMath::Min(View.Width(), 1280);
			const int32 Height = FMath::Max(1, FMath::RoundToInt(double(Width) * View.Height() / View.Width()));
			if (Width != View.Width())
			{
				TArray<FColor> Scaled;
				FImageUtils::ImageResize(View.Width(), View.Height(), Pixels, Width, Height, Scaled, true);
				Pixels = MoveTemp(Scaled);
			}
			BookPicture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8, NAME_None,
			    MakeArrayView(reinterpret_cast<const uint8*>(Pixels.GetData()), Pixels.Num() * sizeof(FColor)));
		}
	}

	const float Reveal = FMath::SmoothStep(.05f, .9f, Elapsed);
	const float Turn = FMath::SmoothStep(1.65f, 3.25f, Elapsed);
	const float Exit = FMath::SmoothStep(4.35f, 5.f, Elapsed);
	const float Fold = FMath::Cos(PI * Turn);
	const float Page = .5f * W * FMath::Lerp(1.f, .78f, Reveal);
	const float Height = H * FMath::Lerp(1.f, .76f, Reveal);
	// Centre the closed book as the fore edge crosses the spine.
	const float Spine = W * .5f + Page * .5f * Turn;
	const float Top = (H - Height) * .5f + Exit * H;
	const float Trim = FMath::Max(1.f, H * .012f * Reveal);
	const FLinearColor Cloth(FColor(38, 92, 88)), Paper(FColor(247, 226, 184)), Gold(FColor(237, 185, 96));
	const FLinearColor Table(FColor(116, 79, 58));
	DrawRect(FLinearColor(Table.R, Table.G, Table.B, Reveal * (1.f - Exit)), 0, 0, W, H);
	const float Right = Page * FMath::Max(0.f, Fold);
	DrawRect(Cloth, Spine - Page - Trim, Top - Trim, Page + Right + 2 * Trim, Height + 2 * Trim);
	DrawRect(Paper, Spine - Page, Top, Page + Right, Height);
	const float Inset = Trim * 1.8f * Reveal;
	const float ImageH = Height - 2 * Inset;
	if (BookPicture)
	{
		DrawTexture(BookPicture, Spine - Page + Inset, Top + Inset, Page - Inset, ImageH, 0, 0, .5, 1, FLinearColor::White, BLEND_Opaque);
		if (Fold > 0.f)
			DrawTexture(BookPicture, Spine, Top + Inset, (Page - Inset) * Fold, ImageH, .5, 0, .5, 1, FLinearColor::White, BLEND_Opaque);
	}
	DrawRect(FLinearColor(0, 0, 0, .18f * Reveal), Spine - Trim * .35f, Top, Trim * .7f, Height);
	if (Fold >= 0.f) return;
	const float Cover = -Fold * Page;
	DrawRect(Cloth, Spine - Cover, Top - Trim, Cover + Trim, Height + Trim * 2);
	const float L = Spine - Cover + Cover * .06f, R = Spine - Cover * .06f;
	DrawRect(Gold, L, Top + Height * .07f, R - L, Trim * .25f);
	DrawRect(Gold, L, Top + Height * .93f, R - L, Trim * .25f);
	DrawRect(Gold, L, Top + Height * .07f, Trim * .25f, Height * .86f);
	DrawRect(Gold, R, Top + Height * .07f, Trim * .25f, Height * .86f);
	if (Turn > .78f && HeadingFont)
	{
		const FString Title = TBText::String(TEXT("Canvas.GameOver"));
		float TextW = 0.f, TextH = 0.f;
		GetTextSize(Title, TextW, TextH, HeadingFont, 1.f);
		const float Scale = FMath::Min(Cover * .7f / FMath::Max(1.f, TextW), Height * .13f / FMath::Max(1.f, TextH));
		DrawText(Title, Paper, Spine - (Cover + TextW * Scale) * .5f, Top + Height * .46f - TextH * Scale * .5f, HeadingFont, Scale);
		const FString Winner = TBText::String(TEXT("Canvas.HumansWin"));
		GetTextSize(Winner, TextW, TextH, HeadingFont, 1.f);
		const float CaptionScale = FMath::Min(Scale * .58f, Cover * .7f / FMath::Max(1.f, TextW));
		DrawText(Winner, Gold, Spine - (Cover + TextW * CaptionScale) * .5f, Top + Height * .59f, HeadingFont, CaptionScale);
	}
}
