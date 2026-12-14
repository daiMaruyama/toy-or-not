// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Input/TBInputSettings.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "Core/TBGameUserSettings.h"
#include "UserSettings/EnhancedInputUserSettings.h"

void UTBDeviceModifier::Install(UInputMappingContext& Context)
{
	for (int32 Index = 0; Index < Context.GetMappings().Num(); ++Index)
	{
		auto& Mapping = Context.GetMapping(Index);
		const bool bMouse = Mapping.Key == EKeys::Mouse2D;
		if (!bMouse && Mapping.Key != EKeys::Gamepad_Left2D && Mapping.Key != EKeys::Gamepad_Right2D) continue;
		auto* Tuning = NewObject<UTBDeviceModifier>(&Context);
		Tuning->bLook = Mapping.Key == EKeys::Gamepad_Right2D;
		// IMC で決めたデッドゾーンの方式・上限と他の修飾子の順番を保つ。
		const int32 Slot = Mapping.Modifiers.IndexOfByPredicate([](const UInputModifier* Mod) { return Cast<UInputModifierDeadZone>(Mod) != nullptr; });
		if (!bMouse && Slot != INDEX_NONE)
		{
			Tuning->Zone = DuplicateObject(CastChecked<UInputModifierDeadZone>(Mapping.Modifiers[Slot]), Tuning);
			Mapping.Modifiers[Slot] = Tuning;
		}
		else
		{
			if (!bMouse) Tuning->Zone = NewObject<UInputModifierDeadZone>(Tuning);
			Mapping.Modifiers.Insert(Tuning, 0);
		}
	}
}

FInputActionValue UTBDeviceModifier::ModifyRaw_Implementation(const UEnhancedPlayerInput* Input, FInputActionValue Value, float Delta)
{
	const auto* Settings = UTBGameUserSettings::Get();
	if (!Zone) return Settings ? FInputActionValue(Value.Get<FVector2D>() * Settings->GetLookScale()) : Value;
	if (Settings) Zone->LowerThreshold = FMath::Min(Settings->GetStickDeadZone(), Zone->UpperThreshold - KINDA_SMALL_NUMBER);
	Value = Zone->ModifyRaw(Input, Value, Delta);
	if (!bLook || !Settings) return Value;
	// マウスは移動量、スティックは角速度。60 fps の感覚を基準にする。
	FVector2D Axis = Value.Get<FVector2D>() * (Settings->GetStickSensitivity() * Delta * 60.f);
	if (Settings->IsStickYInverted()) Axis.Y *= -1.;
	return FInputActionValue(Axis);
}

#if WITH_EDITOR
void UTBInputSettings::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	RuntimeContexts.Reset();
	Super::PostEditChangeProperty(Event);
}
#endif

// アセットの割り当て順と修飾子を保ち、変更のある IMC だけをメモリ上に複製する。
const UInputMappingContext* UTBInputSettings::ResolveContext(const TSoftObjectPtr<UInputMappingContext>& Soft) const
{
	if (Soft.IsNull()) return nullptr;
	const FSoftObjectPath& Path = Soft.ToSoftObjectPath();
	if (const auto* Found = RuntimeContexts.Find(Path)) return Found->Get();
	auto* Source = Soft.LoadSynchronous();
	if (!Source) return nullptr;
	UInputMappingContext* Result = Source;
	for (const auto& Mapping : Source->GetMappings())
	{
		if (Mapping.Key.IsGamepadKey()) continue;
		const FKey* Configured = GamepadDefaults.Find(Mapping.GetMappingName());
		const bool bMenu = Mapping.Action && Mapping.Action == MenuAction.Get();
		if (!Configured && !bMenu) continue;
		const FKey Key = Configured ? *Configured : EKeys::Gamepad_Special_Right;
		if (!Key.IsGamepadKey()) continue;
		const int32 Slot = Source->GetMappings().IndexOfByPredicate([&](const auto& Other)
		{
			return Other.Action == Mapping.Action && Other.Key.IsGamepadKey() && Other.GetMappingName() == Mapping.GetMappingName();
		});
		if (Slot != INDEX_NONE && Source->GetMappings()[Slot].Key == Key) continue;
		if (Result == Source) Result = DuplicateObject<UInputMappingContext>(Source, GetTransientPackage());
		if (Slot != INDEX_NONE) Result->GetMapping(Slot).Key = Key;
		else
		{
			auto& Added = Result->MapKey(Mapping.Action, Key);
			Added = Mapping;
			Added.Key = Key;
		}
	}
	if (Source == CommonContext.Get() && !Source->GetMappings().IsEmpty())
	{
		if (Result == Source) Result = DuplicateObject<UInputMappingContext>(Source, GetTransientPackage());
		UTBDeviceModifier::Install(*Result);
	}
	RuntimeContexts.Emplace(Path, TStrongObjectPtr<UInputMappingContext>(Result));
	return Result;
}

TArray<const UInputMappingContext*> UTBInputSettings::GetAllContexts() const
{
	TArray<const UInputMappingContext*> Result;
	for (const TSoftObjectPtr<UInputMappingContext>* Soft : ContextSlots())
	{
		if (const UInputMappingContext* Context = ResolveContext(*Soft))
		{
			Result.Add(Context);
		}
	}
	return Result;
}

void UTBInputSettings::RegisterContexts(const ULocalPlayer* LocalPlayer)
{
	auto* Input = LocalPlayer ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer) : nullptr;
	auto* User = Input ? Input->GetUserSettings() : nullptr;
	if (!User)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ToonStoryInput] UserSettings is not available; contexts were not registered."));
		return;
	}
	for (const UInputMappingContext* Context : GetDefault<UTBInputSettings>()->GetAllContexts())
	{
		User->RegisterInputMappingContext(Context);
	}
}
