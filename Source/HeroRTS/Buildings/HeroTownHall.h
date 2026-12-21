#pragma once

#include "CoreMinimal.h"
#include "Buildings/HeroBuilding.h"
#include "Buildings/HeroBarracks.h"
#include "HeroTownHall.generated.h"

class AHeroWorker;
class UResourceDropOffComponent;

/**
 * The faction's heart. Workers drop resources here (economy piece), the hero respawns here while
 * it stands, and razing the enemy's is half the win condition (progression piece). It trains
 * workers, and a team's first town hall comes with a few free ones (StartingWorkers in the
 * progression settings). Both of those
 * find it with FindTownHallForTeam and listen to OnBuildingDestroyed.
 */
UCLASS(Config = Game)
class HERORTS_API AHeroTownHall : public AHeroBuilding
{
	GENERATED_BODY()

public:
	AHeroTownHall();

	/** The standing town hall of a team, or null. */
	static AHeroTownHall* FindTownHallForTeam(const UWorld* World, uint8 TeamId);

	/** A spot beside the town hall for a respawning hero or a worker drop-off. */
	UFUNCTION(BlueprintPure, Category = "Town Hall")
	FVector GetDropOffLocation() const;

	/**
	 * Server: a town hall is standing and ready (placed, or in the level at start). Progression
	 * binds this to AHeroRTSGameMode::RegisterTownHall so the hero respawns here.
	 */
	static FOnHeroBuildingEvent OnAnyTownHallReady;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// --- Workers ---

	/**
	 * Server only. Pays for and queues one worker. ArmyCapReached here means the team already has
	 * MaxWorkers workers (queued ones count).
	 */
	EBarracksTrainResult QueueWorker();

	/** Server only. Spawns the worker at the head of the queue now. Normally called by the timer. */
	AHeroWorker* FinishCurrentWorker();

	/**
	 * Server only. Spawns a worker for the owning player beside the town hall and sends it to the
	 * resource its team has fewer workers on. Used for training and the free starting workers.
	 */
	AHeroWorker* SpawnWorker();

	UFUNCTION(BlueprintPure, Category = "Town Hall")
	int32 GetWorkerQueueLength() const { return QueuedWorkers; }

	/** 0..1 progress of the worker being trained. */
	UFUNCTION(BlueprintPure, Category = "Town Hall")
	float GetWorkerTrainProgress() const;

	const FResourceAmount& GetWorkerCost() const { return WorkerCost; }
	int32 GetMaxWorkers() const { return MaxWorkers; }

	/** Live workers on a team. */
	static int32 CountWorkers(const UWorld* World, uint8 InTeamId);

protected:
	virtual void BeginPlay() override;
	virtual void HandleDestroyedOnServer() override;

	void StartNextWorkerIfIdle();
	void OnWorkerTimer();

	UPROPERTY(Config, EditDefaultsOnly, Category = "Town Hall|Workers")
	FResourceAmount WorkerCost;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Town Hall|Workers", meta = (ClampMin = "0"))
	float WorkerTrainSeconds = 8.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Town Hall|Workers", meta = (ClampMin = "1"))
	int32 MaxWorkerQueue = 5;

	/** Most workers a team can have. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Town Hall|Workers", meta = (ClampMin = "0"))
	int32 MaxWorkers = 15;

	UPROPERTY(Replicated)
	int32 QueuedWorkers = 0;

	UPROPERTY(Replicated)
	float CurrentWorkerStartTime = -1.f;

	/** How long the worker in training takes: WorkerTrainSeconds, less with a Muster Horn. */
	UPROPERTY(Replicated)
	float CurrentWorkerTrainSeconds = 0.f;

	FTimerHandle WorkerTimer;

	/** Workers of this team deliver wood and stone here (Economy/). */
	UPROPERTY(VisibleAnywhere, Category = "Town Hall")
	TObjectPtr<UResourceDropOffComponent> DropOff;
};
