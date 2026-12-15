#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "HeroUnitAIController.generated.h"

class AHeroUnit;

/**
 * Carries out an AHeroUnit's current order. Server only (AI controllers don't exist on clients).
 *
 * A small state machine in code, no behaviour tree assets:
 *   Idle   - every AcquireInterval, attack the nearest enemy within the unit's aggro range.
 *   Move   - path to the point, ignoring enemies; go idle on arrival.
 *   Attack - chase the target until in range, then hit it every cooldown; go idle when it dies.
 *            A target the unit picked itself is dropped once it runs past LeashFactor x aggro range.
 *
 * Paths use the navmesh when the level has one, otherwise the unit walks straight at its goal,
 * so it works on the empty template map too.
 */
UCLASS(Config = Game)
class HERORTS_API AHeroUnitAIController : public AAIController
{
	GENERATED_BODY()

public:
	AHeroUnitAIController();

	virtual void Tick(float DeltaSeconds) override;

	/** Team comes from the unit, so damage dealt by this controller counts as the unit's team's. */
	virtual FGenericTeamId GetGenericTeamId() const override;

	/** Server: the nearest live enemy of Unit within Radius, or null. */
	static AActor* FindNearestEnemy(const AHeroUnit* Unit, float Radius);

protected:
	virtual void OnPossess(APawn* InPawn) override;

	void TickIdle(AHeroUnit* Unit, float DeltaSeconds);
	void TickMove(AHeroUnit* Unit);
	void TickAttack(AHeroUnit* Unit);

	/** Starts a move toward a point or actor; falls back to steering straight when there is no path. */
	void MoveTowards(AHeroUnit* Unit, const FVector& Goal, AActor* GoalActor, float Acceptance);

	bool LevelHasNavMesh() const;

	/** Distance from the unit's edge to the target's edge. */
	static float EdgeDistance(const AHeroUnit* Unit, const AActor* Target);

	int32 HandledSerial = -1;
	float AcquireTimer = 0.f;
	float RepathTimer = 0.f;
	double LastAttackTime = -1000.0;
	/** Set when the path request failed; the unit is then steered straight each tick. */
	bool bSteerDirectly = false;
	/** Movement was switched off (stun); the order is re-issued when it comes back. */
	bool bStunned = false;
	FVector SteerGoal = FVector::ZeroVector;

	// --- Tuning. GUESS: first-pass values. ---

	/** Seconds between enemy scans while idle. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Unit AI")
	float AcquireInterval = 0.4f;

	/** Seconds between re-paths while chasing a moving target. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Unit AI")
	float ChaseRepathInterval = 0.5f;

	/** How close counts as arrived for move orders, in cm. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Unit AI")
	float MoveAcceptanceRadius = 60.f;

	/** Auto-picked targets are dropped beyond this multiple of the aggro range. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Unit AI")
	float LeashFactor = 1.5f;
};
