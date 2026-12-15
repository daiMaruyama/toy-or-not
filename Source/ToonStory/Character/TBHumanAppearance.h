// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPtr.h"

class AActor;
class ATBCharacter;

// 人間モデルの先読みと取り付け、各パーツの表示設定を担当する。
class FTBHumanAppearance
{
public:
	UClass* ResolveLook(ATBCharacter& Body, const TSoftClassPtr<AActor>& Wanted);
	static void ReplaceModel(ATBCharacter& Body, UClass* Look, bool bHasChildMesh);
	static void UpdateVisibility(ATBCharacter& Body, bool bToy, bool bHasChildMesh);

private:
	static void ConfigureAssembly(ATBCharacter& Body, AActor* Assembly, bool bHasChildMesh);

	TSharedPtr<struct FStreamableHandle> LookLoad;
	FSoftObjectPath LookLoadPath;
	FDelegateHandle ArrivalGateHandle;
};
