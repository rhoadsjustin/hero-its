#include "Abilities/WarlordEffects.h"

#include "Abilities/WarlordGameplayTags.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"

namespace
{
	FGameplayEffectModifierMagnitude DurationFromCaller()
	{
		FSetByCallerFloat SetByCaller;
		SetByCaller.DataTag = WarlordTags::SetByCaller_Duration;
		return FGameplayEffectModifierMagnitude(SetByCaller);
	}
}

UWarlordStunEffect::UWarlordStunEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = DurationFromCaller();

	FInheritedTagContainer Granted;
	Granted.Added.AddTag(WarlordTags::State_Stunned);
	// In a constructor components must be default subobjects (AddComponent uses NewObject, which asserts here).
	UTargetTagsGameplayEffectComponent* TargetTags =
		CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("StunTags"));
	GEComponents.Add(TargetTags);
	TargetTags->SetAndApplyTargetTagChanges(Granted);
}

UWarlordCooldownEffect::UWarlordCooldownEffect()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	DurationMagnitude = DurationFromCaller();
}
