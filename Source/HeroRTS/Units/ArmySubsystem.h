#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Units/HeroUnit.h"
#include "ArmySubsystem.generated.h"

class AHeroRTSPlayerState;
class AHeroUnit;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnArmyChanged, AHeroRTSPlayerState* /*Player*/);

/**
 * Server-side army bookkeeping: which units each player has, and the army cap.
 *
 * The cap rises with hero level: BaseArmyCap + (level - 1) * ArmyCapPerHeroLevel, at most
 * MaxArmyCap. It is read from AHeroRTSPlayerState::GetHeroLevel each time it is asked, so
 * progression only has to call SetHeroLevel. If the level drops, existing units stay; the
 * player just can't train more until they are under the cap.
 *
 * The barracks should train through SpawnUnitFor (after TrySpend), or check CanAddUnit first.
 * Numbers are config: DefaultGame.ini, [/Script/HeroRTS.ArmySubsystem].
 */
UCLASS(Config = Game)
class HERORTS_API UArmySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The cap formula on its own, so it can be tested and shown in UI. */
	static int32 ComputeArmyCap(int32 HeroLevel, int32 Base, int32 PerLevel, int32 Max);

	UFUNCTION(BlueprintPure, Category = "Army")
	int32 GetArmyCap(const AHeroRTSPlayerState* Player) const;

	UFUNCTION(BlueprintPure, Category = "Army")
	int32 GetArmySize(const AHeroRTSPlayerState* Player) const;

	UFUNCTION(BlueprintPure, Category = "Army")
	bool CanAddUnit(const AHeroRTSPlayerState* Player) const;

	/** Units Player has paid for in barracks queues but not yet trained. */
	int32 CountQueuedUnits(const AHeroRTSPlayerState* Player) const;

	/** Live units owned by Player. */
	TArray<AHeroUnit*> GetUnitsOf(const AHeroRTSPlayerState* Player) const;

	/**
	 * Server only. Spawns a unit for Player if they are under the army cap, otherwise returns null.
	 * Does not spend resources: the caller pays with TrySpend first (or refunds on null).
	 */
	AHeroUnit* SpawnUnitFor(AHeroRTSPlayerState* Player, TSubclassOf<AHeroUnit> UnitClass, const FTransform& Transform);

	/**
	 * Server only. Spawns a unit on a team with no owning player and no cap, for enemy
	 * stand-ins and tests.
	 */
	AHeroUnit* SpawnUnitForTeam(uint8 TeamId, TSubclassOf<AHeroUnit> UnitClass, const FTransform& Transform);

	/** Called by units themselves when they start and when they die or leave. Safe to repeat. */
	void RegisterUnit(AHeroUnit* Unit);
	void UnregisterUnit(AHeroUnit* Unit);

	/** Fires on the server when a player's army size or cap changes. */
	FOnArmyChanged OnArmyChanged;

	/** Fires on the server when any unit dies, once per unit. Killer may be null. */
	FOnHeroUnitDied OnAnyUnitDied;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	void WatchHeroLevel(AHeroRTSPlayerState* Player);
	void HandleHeroLevelChanged(AHeroRTSPlayerState* Player);

	UPROPERTY(Transient)
	TArray<TObjectPtr<AHeroUnit>> Units;

	/** Players whose hero level we already listen to. */
	TSet<TWeakObjectPtr<AHeroRTSPlayerState>> WatchedPlayers;

	// --- Tuning. GUESS: first-pass values. ---

	/** Army cap at hero level 1. */
	UPROPERTY(Config)
	int32 BaseArmyCap = 4;

	/** Extra cap per hero level above 1. */
	UPROPERTY(Config)
	int32 ArmyCapPerHeroLevel = 2;

	UPROPERTY(Config)
	int32 MaxArmyCap = 40;
};
