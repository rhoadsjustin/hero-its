#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "WarlordEffects.generated.h"

/** Grants State.Stunned for SetByCaller.Duration seconds. Re-applying refreshes it. */
UCLASS()
class HERORTS_API UWarlordStunEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UWarlordStunEffect();
};

/** Cooldown for any Warlord ability. The ability adds its cooldown tag and SetByCaller.Duration. */
UCLASS()
class HERORTS_API UWarlordCooldownEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UWarlordCooldownEffect();
};
