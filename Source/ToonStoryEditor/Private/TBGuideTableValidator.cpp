// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBGuideTableValidator.h"
#include "Engine/DataTable.h"
#include "UI/TBGuideRow.h"

bool UTBGuideTableValidator::CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const
{
	const auto* Table = Cast<UDataTable>(InObject);
	return Table && Table->GetRowStruct() == FTBGuideRow::StaticStruct();
}

EDataValidationResult UTBGuideTableValidator::ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context)
{
	const TArray<FString> Problems = TB::Guide::Validate(*CastChecked<UDataTable>(InAsset));
	for (const FString& Problem : Problems) AssetFails(InAsset, FText::FromString(Problem));
	if (Problems.IsEmpty()) AssetPasses(InAsset);
	return GetValidationResult();
}
