// Copyright (c) 2026 Mochilist. All Rights Reserved.
#pragma once

class AStaticMeshActor;
class ULevel;
class UStaticMeshComponent;

namespace TBPushableProps
{
	void ConfigureCharacterCollision(UStaticMeshComponent& Part);
	enum class ESelection { None, TaggedOnly, TaggedOrReviewedMesh };
	ESelection SelectionForLevel(const ULevel& Level);
	bool TryEnable(AStaticMeshActor& Prop, ESelection Selection);
}
