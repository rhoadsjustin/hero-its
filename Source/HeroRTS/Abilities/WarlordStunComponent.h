#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WarlordStunComponent.generated.h"

/**
 * Stun for characters that have no ability system (army units, enemy stand-ins): switches their
 * movement off and back on when the stun ends. A new stun extends, never shortens, the current one.
 * Actors with an ability system are stunned with the State.Stunned tag instead.
 */
UCLASS(ClassGroup = "Warlord")
class HERORTS_API UWarlordStunComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWarlordStunComponent();

	/** Server only. */
	static UWarlordStunComponent* ApplyTo(AActor* Target, float Seconds);

	bool IsStunned() const;

private:
	void EndStun();

	double ExpiresAt = 0.0;
	FTimerHandle EndTimer;
};
