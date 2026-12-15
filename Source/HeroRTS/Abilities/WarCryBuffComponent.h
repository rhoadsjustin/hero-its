#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WarCryBuffComponent.generated.h"

/**
 * Added by War Cry, on the server, to each friendly unit in range. While it lasts the unit's
 * outgoing damage is multiplied (read it with UWarlordCombatLibrary::GetOutgoingDamageMultiplier).
 * A second War Cry refreshes the timer instead of stacking.
 */
UCLASS(ClassGroup = "Warlord")
class HERORTS_API UWarCryBuffComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWarCryBuffComponent();

	/** Adds or refreshes the buff on Target. Server only. */
	static UWarCryBuffComponent* ApplyTo(AActor* Target, float Multiplier, float Seconds);

	bool IsActive() const;
	float GetMultiplier() const { return IsActive() ? Multiplier : 1.f; }

	/** World time when the buff ends. */
	double GetExpiresAt() const { return ExpiresAt; }

private:
	float Multiplier = 1.f;
	double ExpiresAt = 0.0;
};
