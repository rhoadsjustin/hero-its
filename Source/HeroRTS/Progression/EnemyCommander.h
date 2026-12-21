#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "EnemyCommander.generated.h"

class AHeroUnit;
class AProgressionStandIn;

/**
 * Milestone 1 enemy "player". Server only. Keeps a few defenders at the enemy town hall and,
 * from a set time on, sends growing attack waves at the player's base. Wave units attack-move:
 * they fight whatever enemy comes near on the way, then hit the player's town hall (or the
 * nearest other building, or the hero when there is no base yet).
 *
 * Spawned by AHeroRTSGameMode next to the enemy town hall stand-in. Stops when that town hall
 * falls. Numbers live in Project Settings > Game > Hero RTS Progression, "Enemy|Army".
 */
UCLASS(NotPlaceable, Transient)
class HERORTS_API AEnemyCommander : public AInfo
{
	GENERATED_BODY()

public:
	AEnemyCommander();

	/** Server. The town hall this commander serves; its team is the enemy team. */
	void SetTownHall(AProgressionStandIn* InTownHall);

	/** Server. Spawns the next wave now, whatever the timer says. Returns the units spawned. */
	int32 LaunchWave();

	/** Server. One decision step for every unit (normally on a timer). */
	void UpdateUnits();

	int32 GetWavesLaunched() const { return WavesLaunched; }
	const TArray<TObjectPtr<AHeroUnit>>& GetAttackers() const { return Attackers; }
	int32 GetLivingDefenders() const;
	int32 GetLivingAttackers() const;

	/**
	 * What wave units are heading for right now, or null. OnlyTeam limits it to one team, as long
	 * as that team has anything left to attack.
	 */
	AActor* FindWaveGoal(int32 OnlyTeam = INDEX_NONE) const;

	/** Whose turn it is to be attacked by wave number Wave: opponents with a town hall take turns. */
	int32 PickWaveTeam(int32 Wave) const;

protected:
	virtual void BeginPlay() override;

	void OnThink();
	void SpawnDefender(int32 Slot);
	FVector GetDefenderPost(int32 Slot) const;
	FVector GetFront() const;
	uint8 GetTeamId() const;
	bool IsTownHallStanding() const;
	void CommandAttacker(AHeroUnit* Unit, AActor* Goal);

	UPROPERTY(Transient)
	TObjectPtr<AProgressionStandIn> TownHall;

	/** Indexed by defender slot; null or dead when the slot is empty. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AHeroUnit>> Defenders;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AHeroUnit>> Attackers;

	/** The team each attacker was sent against. */
	TMap<TWeakObjectPtr<AHeroUnit>, int32> AttackerTeams;

	/** Where the enemy town hall stands. */
	FVector Home = FVector::ZeroVector;

	FTimerHandle ThinkTimer;
	float ThinkInterval = 0.5f;
	float NextWaveTime = -1.f;
	float NextDefenderTime = 0.f;
	int32 WavesLaunched = 0;
	bool bDefendersPlaced = false;
};
