#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ProgressionStandIns.generated.h"

class UStaticMeshComponent;

/**
 * Milestone 1 stand-in enemies: a static enemy town hall, an enemy hero who never fights back,
 * and target dummies. Each takes damage through AActor::TakeDamage (the shared damage rule) and
 * reports its death to AHeroRTSGameMode::ReportKill. Placeholder shapes until art exists.
 */
UCLASS(Abstract)
class HERORTS_API AProgressionStandIn : public AActor
{
	GENERATED_BODY()

public:
	AProgressionStandIn();

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	UFUNCTION(BlueprintPure, Category = "Stand-in")
	uint8 GetTeamId() const { return TeamId; }

	UFUNCTION(BlueprintPure, Category = "Stand-in")
	float GetHealth() const { return Health; }

	UFUNCTION(BlueprintPure, Category = "Stand-in")
	bool IsDead() const { return bDead; }

	/** Server. Brings the stand-in back at full health at its starting place. */
	virtual void Revive();

protected:
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Health when MaxHealth is left at 0. Comes from UHeroRTSProgressionSettings. */
	virtual float GetDefaultMaxHealth() const PURE_VIRTUAL(AProgressionStandIn::GetDefaultMaxHealth, return 100.f;);

	/** Buildings take less damage from heroes (see UWarlordCombatLibrary::GetBuildingDamageMultiplier). */
	virtual bool IsStructure() const { return false; }

	/** Server, after death has been reported. */
	virtual void OnDied(AController* Killer) {}

	void SetDeadVisuals(bool bIsDead);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stand-in")
	TObjectPtr<UStaticMeshComponent> Body;

	/** The enemy side by default. The player's team is 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stand-in")
	uint8 TeamId = 1;

	/** 0 uses the project setting for this kind of stand-in. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stand-in", meta = (ClampMin = "0"))
	float MaxHealth = 0.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stand-in")
	float Health = 0.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stand-in")
	bool bDead = false;

	FTransform HomeTransform;
};

/** The enemy town hall. Razing it stops the enemy hero from respawning. */
UCLASS()
class HERORTS_API AEnemyTownHallStandIn : public AProgressionStandIn
{
	GENERATED_BODY()

public:
	AEnemyTownHallStandIn();

protected:
	virtual void BeginPlay() override;
	virtual bool IsStructure() const override { return true; }
	virtual float GetDefaultMaxHealth() const override;
};

/**
 * The enemy hero. Respawns at its home while its town hall stands; killing it after that wins.
 * Guards its base: it goes after player heroes and units that come near home (never further than
 * the leash) and hits them. Shield Bash stuns it. Numbers: "Enemy|Hero" in the progression settings.
 */
UCLASS()
class HERORTS_API AEnemyHeroStandIn : public AProgressionStandIn
{
	GENERATED_BODY()

public:
	AEnemyHeroStandIn();

	virtual void Revive() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Server. The enemy it is going after, or null. */
	AActor* GetCombatTarget() const { return CombatTarget.Get(); }

	/** Server. Picks the nearest hostile hero or unit within aggro range of home, or null. */
	AActor* FindCombatTarget() const;

protected:
	virtual void BeginPlay() override;
	virtual float GetDefaultMaxHealth() const override;

	void StepToward(const FVector& Goal, float DeltaSeconds);

	TWeakObjectPtr<AActor> CombatTarget;
	float RetargetTimer = 0.f;
	double LastAttackTime = -1000.0;
};

/** A passive target that gives a little XP and comes back after a delay. */
UCLASS()
class HERORTS_API ATargetDummy : public AProgressionStandIn
{
	GENERATED_BODY()

public:
	ATargetDummy();

protected:
	virtual float GetDefaultMaxHealth() const override;
	virtual void OnDied(AController* Killer) override;

	FTimerHandle ReviveTimer;
};
