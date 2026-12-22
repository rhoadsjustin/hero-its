#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Game/HeroRTSTypes.h"
#include "HeroRTSProgressionSettings.generated.h"

/**
 * Every number for hero XP, the age purchase, respawn and the milestone 1 enemy stand-ins.
 * Edit under Project Settings > Game > Hero RTS Progression (saved to DefaultGame.ini).
 *
 * All defaults are GUESSES: the handoff leaves hero level count, age cost and respawn cost open.
 */
/** One resource node laid out around a player start when the map has none. */
USTRUCT(BlueprintType)
struct HERORTS_API FStartingResourceNode
{
	GENERATED_BODY()

	/** Offset from the player start in cm. X points at the enemy base, Y to its right. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match Start")
	FVector2D Offset = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match Start")
	EHeroResource Type = EHeroResource::Wood;

	/** 0 uses the node's config default for its type. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Match Start", meta = (ClampMin = "0"))
	int32 Amount = 0;
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Hero RTS Progression"))
class HERORTS_API UHeroRTSProgressionSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UHeroRTSProgressionSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	// --- Hero level ---

	/** Total XP needed to reach level 2, 3, 4 and so on, ascending. Max level is entries + 1. */
	UPROPERTY(Config, EditAnywhere, Category = "Hero Level")
	TArray<int32> TotalXPForLevel;

	UPROPERTY(Config, EditAnywhere, Category = "Hero Level|XP per kill", meta = (ClampMin = "0"))
	int32 XPForUnit = 30;

	UPROPERTY(Config, EditAnywhere, Category = "Hero Level|XP per kill", meta = (ClampMin = "0"))
	int32 XPForHero = 100;

	UPROPERTY(Config, EditAnywhere, Category = "Hero Level|XP per kill", meta = (ClampMin = "0"))
	int32 XPForBuilding = 40;

	UPROPERTY(Config, EditAnywhere, Category = "Hero Level|XP per kill", meta = (ClampMin = "0"))
	int32 XPForTownHall = 150;

	UPROPERTY(Config, EditAnywhere, Category = "Hero Level|XP per kill", meta = (ClampMin = "0"))
	int32 XPForTargetDummy = 10;

	/**
	 * Dummies stop giving XP once the hero reaches this level, so the later levels (and the army
	 * cap that comes with them) have to be earned against enemies that fight back. 0 = no limit.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Hero Level|XP per kill", meta = (ClampMin = "0"))
	int32 TargetDummyMaxHeroLevel = 2;

	/**
	 * Share of the kill XP the hero gets when one of its army units makes the kill (0 = none,
	 * 1 = same as the hero's own kills). Tower kills never give XP.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Hero Level|XP per kill", meta = (ClampMin = "0", ClampMax = "1"))
	float ArmyKillXPShare = 0.5f;

	/** Level for a running XP total, given the thresholds above. Never below 1. */
	static int32 LevelForXP(int32 XP, const TArray<int32>& Thresholds);

	int32 GetMaxHeroLevel() const { return TotalXPForLevel.Num() + 1; }

	// --- Faction age ---

	/** Price of Age 2. */
	UPROPERTY(Config, EditAnywhere, Category = "Faction Age")
	FResourceAmount Age2Cost;

	/** Price of Age 3 (the Warlord's warhammer). */
	UPROPERTY(Config, EditAnywhere, Category = "Faction Age")
	FResourceAmount Age3Cost;

	/** Highest age that can be bought in this build. */
	UPROPERTY(Config, EditAnywhere, Category = "Faction Age")
	EFactionAge MaxFactionAge = EFactionAge::Age3;

	/** Price to advance from Age to the next one; zero when there is no next age. */
	FResourceAmount GetCostToAdvanceFrom(EFactionAge Age) const;

	// --- Respawn ---

	/**
	 * Seconds from hero death to respawn at hero level 1. Decided 2026-12-17: the timer grows with
	 * hero level, so late deaths cost more (no resource cost).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Respawn", meta = (ClampMin = "0"))
	float HeroRespawnDelay = 8.f;

	/** Extra seconds per hero level above 1. GUESS: 5 s, so level 5 waits 28 s. */
	UPROPERTY(Config, EditAnywhere, Category = "Respawn", meta = (ClampMin = "0"))
	float HeroRespawnDelayPerLevel = 5.f;

	/** Cap on the respawn timer, in seconds (0 = no cap). */
	UPROPERTY(Config, EditAnywhere, Category = "Respawn", meta = (ClampMin = "0"))
	float MaxHeroRespawnDelay = 60.f;

	/** Respawn time for a hero of HeroLevel (levels below 1 count as 1). */
	float GetRespawnDelay(int32 HeroLevel) const;

	/** How far in front of the town hall the hero reappears. */
	UPROPERTY(Config, EditAnywhere, Category = "Respawn", meta = (ClampMin = "0"))
	float RespawnDistanceFromTownHall = 700.f;

	/** Seconds a dead hero's body stays before it is removed. */
	UPROPERTY(Config, EditAnywhere, Category = "Respawn", meta = (ClampMin = "0.1"))
	float DeadHeroLifeSpan = 5.f;

	// --- Match start ---

	/** What each player has when the match begins. Enough for a town hall and a couple of workers. */
	UPROPERTY(Config, EditAnywhere, Category = "Match Start")
	FResourceAmount StartingResources;

	/** Free workers that come out of a team's first town hall. */
	UPROPERTY(Config, EditAnywhere, Category = "Match Start", meta = (ClampMin = "0"))
	int32 StartingWorkers = 3;

	/** Resource nodes laid out around the first player start when the map has none. */
	UPROPERTY(Config, EditAnywhere, Category = "Match Start")
	bool bSpawnResourceNodesWhenMissing = true;

	UPROPERTY(Config, EditAnywhere, Category = "Match Start")
	TArray<FStartingResourceNode> StartingResourceNodes;

	// --- Milestone 1 enemy stand-ins ---

	// --- Multiplayer ---

	/**
	 * Decided 2026-12-17: people play against each other. Each human gets their own team (the
	 * AI faction keeps its own), so a two-player match is a free-for-all with the AI.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Multiplayer")
	bool bEachPlayerOwnTeam = true;

	/**
	 * Where the second, third... player's base goes, relative to the first player start, when the
	 * map has no PlayerStart tagged for that player ("Player2", "Player3"...). Spots without ground
	 * are skipped. GUESS: to the sides, away from the AI base and the first player's woods.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Multiplayer")
	TArray<FVector> ExtraPlayerBaseOffsets;

	/** Closest an extra player's base may be to another player's start, in cm. */
	UPROPERTY(Config, EditAnywhere, Category = "Multiplayer", meta = (ClampMin = "0"))
	float MinBaseSeparation = 2000.f;

	/** Ground needed this far (cm) around an extra player's base spot, so their buildings fit. */
	UPROPERTY(Config, EditAnywhere, Category = "Multiplayer", meta = (ClampMin = "0"))
	float BaseClearRadius = 1500.f;

	/** Lay out StartingResourceNodes around each extra player's base too (when the map had none). */
	UPROPERTY(Config, EditAnywhere, Category = "Multiplayer")
	bool bSpawnResourceNodesForExtraPlayers = true;

	/** The lowest team id not in Taken. */
	static uint8 PickFreeTeam(const TSet<uint8>& Taken);

	/** Spawn an enemy town hall, enemy hero and dummies at match start if the map has none. */
	UPROPERTY(Config, EditAnywhere, Category = "Stand-ins")
	bool bSpawnStandInsWhenMissing = true;

	/** Where the enemy base goes, relative to the first player start. */
	UPROPERTY(Config, EditAnywhere, Category = "Stand-ins")
	FVector EnemyBaseOffset = FVector(3000.f, 0.f, 0.f);

	/** Dummies are placed on the way to the enemy base. */
	UPROPERTY(Config, EditAnywhere, Category = "Stand-ins", meta = (ClampMin = "0"))
	int32 TargetDummyCount = 3;

	UPROPERTY(Config, EditAnywhere, Category = "Stand-ins", meta = (ClampMin = "1"))
	float EnemyTownHallHealth = 3000.f;

	UPROPERTY(Config, EditAnywhere, Category = "Stand-ins", meta = (ClampMin = "1"))
	float EnemyHeroHealth = 600.f;

	UPROPERTY(Config, EditAnywhere, Category = "Stand-ins", meta = (ClampMin = "1"))
	float TargetDummyHealth = 150.f;

	/** Dummies come back after this many seconds so there is always something to train on. */
	UPROPERTY(Config, EditAnywhere, Category = "Stand-ins", meta = (ClampMin = "0"))
	float TargetDummyRespawnDelay = 10.f;

	// --- Enemy hero (stand-in) combat ---

	/** The enemy hero attacks player units, workers and heroes that come this close to its home. */
	UPROPERTY(Config, EditAnywhere, Category = "Enemy|Hero", meta = (ClampMin = "0"))
	float EnemyHeroAggroRange = 1000.f;

	/** It never chases further than this from home. */
	UPROPERTY(Config, EditAnywhere, Category = "Enemy|Hero", meta = (ClampMin = "0"))
	float EnemyHeroLeashRange = 1500.f;

	UPROPERTY(Config, EditAnywhere, Category = "Enemy|Hero", meta = (ClampMin = "0"))
	float EnemyHeroMoveSpeed = 380.f;

	/** Reach from its edge to the target's edge, in cm. */
	UPROPERTY(Config, EditAnywhere, Category = "Enemy|Hero", meta = (ClampMin = "0"))
	float EnemyHeroAttackRange = 170.f;

	UPROPERTY(Config, EditAnywhere, Category = "Enemy|Hero", meta = (ClampMin = "0"))
	float EnemyHeroDamage = 35.f;

	UPROPERTY(Config, EditAnywhere, Category = "Enemy|Hero", meta = (ClampMin = "0.1"))
	float EnemyHeroAttackInterval = 1.4f;

	// --- Enemy army (spawned by AEnemyCommander) ---

	/** Units that guard the enemy town hall from the start. */
	UPROPERTY(Config, EditAnywhere, Category = "Enemy|Army", meta = (ClampMin = "0"))
	int32 EnemyDefenderCount = 4;

	/** Seconds between replacing a fallen defender, while the enemy town hall stands. */
	UPROPERTY(Config, EditAnywhere, Category = "Enemy|Army", meta = (ClampMin = "1"))
	float EnemyDefenderReplaceSeconds = 45.f;

	/** Seconds into the match before the first attack wave. 0 = no waves. */
	UPROPERTY(Config, EditAnywhere, Category = "Enemy|Army", meta = (ClampMin = "0"))
	float EnemyFirstWaveSeconds = 210.f;

	UPROPERTY(Config, EditAnywhere, Category = "Enemy|Army", meta = (ClampMin = "1"))
	float EnemyWaveIntervalSeconds = 120.f;

	/** Units in the first wave; each later wave brings one more, up to the max. */
	UPROPERTY(Config, EditAnywhere, Category = "Enemy|Army", meta = (ClampMin = "1"))
	int32 EnemyFirstWaveSize = 3;

	UPROPERTY(Config, EditAnywhere, Category = "Enemy|Army", meta = (ClampMin = "1"))
	int32 EnemyMaxWaveSize = 8;
};
