#pragma once

#include "CoreMinimal.h"
#include "Units/HeroUnit.h"
#include "GearGuard.generated.h"

/**
 * A neutral soldier guarding a gear chest. Fights any player's hero or soldiers that come close
 * (HeroRTSTeams::MayAutoAttack), walks back to its post when drawn too far away, and heals to
 * full once it is back, so a guard can't be worn down by hit and run. All server-side.
 * Stats are config: [/Script/HeroRTS.GearGuard] and [/Script/HeroRTS.GearGuardChampion].
 */
UCLASS(Config = Game)
class HERORTS_API AGearGuard : public AHeroUnit
{
	GENERATED_BODY()

public:
	AGearGuard();

	/** Server only. Where the guard stands, and the way it faces there. */
	void SetPost(const FVector& Location, const FRotator& Facing);

	/** Server only. Goes home if it should. Runs on a timer; tests call it directly. */
	void CheckPost();

	bool IsReturning() const { return bReturning; }

protected:
	virtual void BeginPlay() override;

	/** Guards give up a chase this far from their post, in cm. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Guard")
	float LeashDistance = 1300.f;

private:
	FVector Post = FVector::ZeroVector;
	FRotator PostFacing = FRotator::ZeroRotator;
	bool bHasPost = false;
	/** Walking home after a chase: heals on arrival. */
	bool bReturning = false;
	FTimerHandle PostTimer;
};

/** The bigger, tougher guard at a hard spot. */
UCLASS(Config = Game)
class HERORTS_API AGearGuardChampion : public AGearGuard
{
	GENERATED_BODY()

public:
	AGearGuardChampion();

	/** Drawn (and collides) this much larger than a normal guard. */
	static constexpr float BodyScale = 1.25f;
};
