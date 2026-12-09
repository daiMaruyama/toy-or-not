// Copyright (c) 2026 Mochilist. All Rights Reserved.
#include "Core/TBGameState.h"
#include "Core/TBLobbySettings.h"
#include "Engine/Level.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"

// 撮影位置は各ステージの TargetPoint から一度だけ読む。目印のない既存マップは DA の構図を使う。
void ATBGameState::ReadResultMarks()
{
	const auto* Defaults = TB::PresentationData().StageFraming.Find(TBLobbySettings::StageIndex(GetWorld()));
	if (!Defaults) return;
	StageFraming = *Defaults;
	auto& Book = StageFraming->Book;
	auto& Tidy = StageFraming->Tidy;
	TMap<FName, FTransform> Marks;
	static const FName TidyPropTags[] = {TEXT("TB.Tidy.Prop1"), TEXT("TB.Tidy.Prop2"), TEXT("TB.Tidy.Prop3")};
	TidyRoomProps.SetNum(UE_ARRAY_COUNT(TidyPropTags));
	for (AActor* Actor : GetWorld()->PersistentLevel->Actors)
	{
		if (const auto* Point = Cast<ATargetPoint>(Actor))
		{
			for (FName Tag : Point->Tags) Marks.Add(Tag, Point->GetActorTransform());
		}
		else if (auto* Prop = Cast<AStaticMeshActor>(Actor))
		{
			for (int32 I = 0; I < TidyRoomProps.Num(); ++I)
				if (Prop->ActorHasTag(TidyPropTags[I])) TidyRoomProps[I] = Prop;
		}
	}
	if (const auto* T = Marks.Find(TEXT("TB.Book.Table")))
	{
		Book.Tabletop = T->GetLocation();
		Book.Yaw = T->Rotator().Yaw;
	}
	if (const auto* T = Marks.Find(TEXT("TB.Book.Floor"))) Book.Floor = T->GetLocation();
	if (const auto* T = Marks.Find(TEXT("TB.Tidy.Floor"))) Tidy.FloorMark = *T;
	const auto ReadOffset = [&Marks](FName Tag, const FTransform& Origin, FVector& Offset)
	{
		if (const auto* T = Marks.Find(Tag)) Offset = Origin.InverseTransformPosition(T->GetLocation());
	};
	ReadOffset(TEXT("TB.Book.FreeEye"), Book.FloorPose(), Book.FreeEye);
	ReadOffset(TEXT("TB.Book.FreeAim"), Book.FloorPose(), Book.FreeTarget);
	ReadOffset(TEXT("TB.Tidy.PanEye"), Tidy.FloorMark, Tidy.PanEye);
	ReadOffset(TEXT("TB.Tidy.PanAim"), Tidy.FloorMark, Tidy.PanTarget);
	ReadOffset(TEXT("TB.Tidy.FreeEye"), Tidy.FloorMark, Tidy.FreeEye);
	ReadOffset(TEXT("TB.Tidy.FreeAim"), Tidy.FloorMark, Tidy.FreeTarget);
}
