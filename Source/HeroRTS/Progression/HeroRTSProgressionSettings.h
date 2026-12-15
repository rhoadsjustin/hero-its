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
	int32 XPForUnit = 20;

	UPROPERTY(Config, EditAnywhere, Category = "Hero Level|XP per kill", meta = (ClampMin = "0"))
	int32 XPForHero = 100;

	UPROPERTY(Config, EditAnywhere, Category = "Hero Level|XP per kill", meta = (ClampMin = "0"))
	int32 XPForBuilding = 40;

	UPROPERTY(Config, EditAnywhere, Category = "Hero Level|XP per kill", meta = (ClampMin = "0"))
	int32 XPForTownHall = 150;

	UPROPERTY(Config, EditAnywhere, Category = "Hero Level|XP per kill", meta = (ClampMin = "0"))
	int32 XPForTargetDummy = 10;

	/** Level for a running XP total, given the thresholds above. Never below 1. */
	static int32 LevelForXP(int32 XP, const TArray<int32>& Thresholds);

	int32 GetMaxHeroLevel() const { return TotalXPForLevel.Num() + 1; }

	// --- Faction age ---

	/** Price of Age 2. Milestone 1 stops at Age 2. */
	UPROPERTY(Config, EditAnywhere, Category = "Faction Age")
	FResourceAmount Age2Cost;

	/** Highest age that can be bought in this build. */
	UPROPERTY(Config, EditAnywhere, Category = "Faction Age")
	EFactionAge MaxFactionAge = EFactionAge::Age2;

	// --- Respawn ---

	/** Seconds from hero death to respawn. Flat for now: respawn cost is an open design question. */
	UPROPERTY(Config, EditAnywhere, Category = "Respawn", meta = (ClampMin = "0"))
	float HeroRespawnDelay = 8.f;

	/** How far in front of the town hall the hero reappears. */
	UPROPERTY(Config, EditAnywhere, Category = "Respawn", meta = (ClampMin = "0"))
	float RespawnDistanceFromTownHall = 700.f;

	/** Seconds a dead hero's body stays before it is removed. */
	UPROPERTY(Config, EditAnywhere, Category = "Respawn", meta = (ClampMin = "0.1"))
	float DeadHeroLifeSpan = 5.f;

	// --- Milestone 1 enemy stand-ins ---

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
	float EnemyTownHallHealth = 2000.f;

	UPROPERTY(Config, EditAnywhere, Category = "Stand-ins", meta = (ClampMin = "1"))
	float EnemyHeroHealth = 600.f;

	UPROPERTY(Config, EditAnywhere, Category = "Stand-ins", meta = (ClampMin = "1"))
	float TargetDummyHealth = 150.f;

	/** Dummies come back after this many seconds so there is always something to train on. */
	UPROPERTY(Config, EditAnywhere, Category = "Stand-ins", meta = (ClampMin = "0"))
	float TargetDummyRespawnDelay = 10.f;
};
