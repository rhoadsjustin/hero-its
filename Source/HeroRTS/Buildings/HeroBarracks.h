#pragma once

#include "CoreMinimal.h"
#include "Buildings/HeroBuilding.h"
#include "HeroBarracks.generated.h"

class AHeroBarracks;

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnBarracksUnitTrained, AHeroBarracks*, APawn*);

/**
 * Asked before a unit is queued. The army piece binds it to enforce the army cap from hero level.
 * Unbound means "allowed".
 */
DECLARE_DELEGATE_RetVal_TwoParams(bool, FCanBarracksTrainUnit, const AHeroBarracks*, const AHeroRTSPlayerState*);

/** Why a train request was refused, for UI and tests. */
UENUM(BlueprintType)
enum class EBarracksTrainResult : uint8
{
	Queued,
	NoUnitClass,
	QueueFull,
	ArmyCapReached,
	CannotAfford,
	NotAllowed
};

/**
 * Trains the one milestone 1 unit type. Requests are paid with TrySpend when queued, trained
 * one at a time, and spawned in front of the building owned by the owning player's controller.
 */
UCLASS(Config = Game)
class HERORTS_API AHeroBarracks : public AHeroBuilding
{
	GENERATED_BODY()

public:
	AHeroBarracks();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only. Pays and queues one unit. */
	EBarracksTrainResult QueueUnit();

	/** Server only. Spawns the unit at the head of the queue now. Normally called by the timer. */
	APawn* FinishCurrentUnit();

	UFUNCTION(BlueprintPure, Category = "Barracks")
	int32 GetQueueLength() const { return QueuedUnits; }

	/** 0..1 progress of the unit being trained. */
	UFUNCTION(BlueprintPure, Category = "Barracks")
	float GetTrainProgress() const;

	const FResourceAmount& GetUnitCost() const { return UnitCost; }

	/** For tests and for the army piece until it sets UnitClass in config. */
	void SetUnitClass(TSubclassOf<APawn> InClass) { UnitClassOverride = InClass; }

	FVector GetRallyPoint() const;

	/** Server: a unit left the barracks. The army piece listens to register it. */
	FOnBarracksUnitTrained OnUnitTrained;

	/** Server: army cap hook, shared by every barracks. */
	static FCanBarracksTrainUnit CanTrainUnit;

protected:
	virtual void HandleDestroyedOnServer() override;

	TSubclassOf<APawn> ResolveUnitClass() const;
	void StartNextIfIdle();
	void OnTrainTimer();

	/** The unit class. Set by the army piece in Config/DefaultGame.ini once units exist. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Barracks")
	TSoftClassPtr<APawn> UnitClass;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Barracks")
	FResourceAmount UnitCost;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Barracks", meta = (ClampMin = "0"))
	float TrainSeconds = 10.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Barracks", meta = (ClampMin = "1"))
	int32 MaxQueue = 5;

	UPROPERTY(Transient)
	TSubclassOf<APawn> UnitClassOverride;

	UPROPERTY(Replicated)
	int32 QueuedUnits = 0;

	UPROPERTY(Replicated)
	float CurrentUnitStartTime = -1.f;

	/** How long the unit in training takes: TrainSeconds, less with a Muster Horn. */
	UPROPERTY(Replicated)
	float CurrentUnitTrainSeconds = 0.f;

	FTimerHandle TrainTimer;
};
