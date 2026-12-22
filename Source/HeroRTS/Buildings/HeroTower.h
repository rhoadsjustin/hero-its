#pragma once

#include "CoreMinimal.h"
#include "Buildings/HeroBuilding.h"
#include "Engine/NetSerialization.h"
#include "HeroTower.generated.h"

/**
 * The defensive structure. On the server it looks for the nearest enemy pawn or building in
 * range every FireInterval seconds and hits it with UGameplayStatics::ApplyDamage, so it can
 * damage heroes, units and buildings without knowing their classes.
 */
UCLASS(Config = Game)
class HERORTS_API AHeroTower : public AHeroBuilding
{
	GENERATED_BODY()

public:
	AHeroTower();

	/** Server. The nearest enemy pawn or building within Range, or null. */
	AActor* FindTarget() const;

	/** Server. Picks a target and shoots once. Returns the actor hit, or null. */
	AActor* FireOnce();

	float GetRange() const { return Range; }

protected:
	virtual void BeginPlay() override;
	virtual void HandleDestroyedOnServer() override;

	void OnFireTimer();

	UPROPERTY(Config, EditDefaultsOnly, Category = "Tower")
	float Range = 1500.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Tower")
	float DamagePerShot = 20.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Tower", meta = (ClampMin = "0.1"))
	float FireInterval = 1.5f;

	/** Everywhere: shows an arrow flying to the target. Cosmetic; the hit has already landed. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShotFired(FVector_NetQuantize At);

	FTimerHandle FireTimer;
};
