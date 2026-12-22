#pragma once

#include "CoreMinimal.h"

class AActor;

/**
 * Health, team and size of anything that fights, read the same way whatever its class (hero, unit,
 * building, enemy stand-in). Read-only and built from replicated state, so it works on clients.
 * The HUD's health bars and the hit feedback use it.
 */
struct HERORTS_API FHeroVitals
{
	float Health = 0.f;
	float MaxHealth = 0.f;
	uint8 TeamId = 255;
	bool bDead = false;
	bool bBuilding = false;
	bool bHero = false;
	/** Practice dummies: they show a health bar but never raise alarms. */
	bool bDummy = false;
	/** From the actor's location up to its head or roof, in cm. */
	float HalfHeight = 90.f;

	float GetFraction() const { return MaxHealth > 0.f ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f; }

	/** False when Actor is nothing that fights. */
	static bool Read(const AActor* Actor, FHeroVitals& Out);

	/** Calls Visit for every fighting actor in the world, dead ones included. */
	static void ForEach(const UWorld* World, TFunctionRef<void(AActor*, const FHeroVitals&)> Visit);
};
