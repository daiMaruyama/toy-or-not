// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "GamePlay/Items/TBItemBase.h"
#include "TBCarryableItem.generated.h"

UCLASS(Abstract, Blueprintable)
class TOONSTORY_API ATBCarryableItem : public ATBItemBase
{
	GENERATED_BODY()

public:
	ATBCarryableItem();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void ResetForRound() override;

	bool PutDown(ATBCharacter* Character);
	void ReturnToPlacement();

protected:
	bool IsCarried() const { return Holder.IsValid(); }
	virtual void OnPickedUp() {}
	virtual void OnPlaced() {}
	virtual bool CanPerformAction_Implementation(const FTBInteractionContext& Context) const override;
	virtual bool PerformAction_Implementation(const FTBInteractionContext& Context) override;

private:
	void ReleaseHolder();
	void FinishPlacement(const FTransform& Placement);
	TWeakObjectPtr<ATBCharacter> Holder;
	FTransform InitialPlacement;
	FTransform LastPlacement;
};
