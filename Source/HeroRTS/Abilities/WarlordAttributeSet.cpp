#include "Abilities/WarlordAttributeSet.h"

#include "Net/UnrealNetwork.h"

UWarlordAttributeSet::UWarlordAttributeSet()
{
	InitMaxHealth(1000.f);
	InitHealth(1000.f);
}

void UWarlordAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION_NOTIFY(UWarlordAttributeSet, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UWarlordAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);
}

void UWarlordAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
	}
	else if (Attribute == GetMaxHealthAttribute())
	{
		NewValue = FMath::Max(1.f, NewValue);
	}
}

void UWarlordAttributeSet::OnRep_Health(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWarlordAttributeSet, Health, OldValue);
}

void UWarlordAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UWarlordAttributeSet, MaxHealth, OldValue);
}
