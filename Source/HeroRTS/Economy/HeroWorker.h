#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Game/HeroRTSTypes.h"
#include "HeroWorker.generated.h"

class AHeroRTSPlayerState;
class AResourceNode;
class AHeroBuilding;
class UResourceDropOffComponent;
class UHeroCharacterArtComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EWorkerState : uint8
{
	/** Nothing to do: no node in reach, or told to stop. */
	Idle,
	MovingToNode,
	Gathering,
	/** Carrying a load back to the nearest town hall (drop-off) of its team. */
	Returning,
	/** Walking to a point the player picked in command view; idles there. */
	MovingToPoint,
	/** Fixing a damaged building of its team (walking there first), paying as it goes. */
	Repairing
};

/**
 * A worker that gathers wood or stone from resource nodes and carries it to its team's
 * drop-off (the town hall), crediting the owning player's resources on delivery.
 *
 * The gather loop runs on the server only. With bAutoGather the worker looks for the nearest
 * node of PreferredResource when idle; selection and orders (Units/) can call OrderGather.
 * Numbers come from config ([/Script/HeroRTS.HeroWorker] in DefaultGame.ini).
 */
UCLASS(Config = Game)
class HERORTS_API AHeroWorker : public ACharacter
{
	GENERATED_BODY()

public:
	AHeroWorker();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	/** Server only. Sets the player credited for deliveries; the worker takes that player's team. */
	void SetOwningPlayer(AHeroRTSPlayerState* InPlayer);

	UFUNCTION(BlueprintPure, Category = "Economy")
	AHeroRTSPlayerState* GetOwningPlayer() const;

	UFUNCTION(BlueprintPure, Category = "Economy")
	uint8 GetTeamId() const { return TeamId; }

	/** Server only. Gather from Node until it runs out, then from the nearest node of the same type. */
	void OrderGather(AResourceNode* Node);

	/** Server only. Drops the current job (keeps anything carried) and stops auto-gathering. */
	void OrderStop();

	/**
	 * Server only. Drops the current job and walks to Location, then waits there. The worker
	 * keeps anything it carries and stops auto-gathering until it is ordered to gather again.
	 */
	void OrderMoveTo(const FVector& Location);

	/**
	 * Server only. Repairs Building (same team, damaged, still standing), then goes back to
	 * gathering. Returns false if the building can't be repaired by this worker.
	 */
	bool OrderRepair(AHeroBuilding* Building);

	/** The building being repaired, if any. */
	AHeroBuilding* GetRepairTarget() const { return RepairTarget.Get(); }

	/**
	 * Resources a repair of HealthAdded costs for a building of MaxHealth that cost BuildCost:
	 * CostShare of the build cost for a full repair, pro rata. Fractions carry over in InOutCarry.
	 */
	static FResourceAmount ComputeRepairCost(const FResourceAmount& BuildCost, float MaxHealth, float HealthAdded,
		float CostShare, FVector2D& InOutCarry);

	/** Where an OrderMoveTo is headed (meaningful in MovingToPoint). */
	FVector GetPointGoal() const { return PointGoal; }

	/** Local: shows or hides the command view selection ring. */
	void SetSelectedVisual(bool bSelected);

	UFUNCTION(BlueprintPure, Category = "Economy")
	EWorkerState GetWorkerState() const { return WorkerState; }

	UFUNCTION(BlueprintPure, Category = "Economy")
	FResourceAmount GetCarried() const { return Carried; }

	/** The resource the worker is gathering (or last gathered). */
	EHeroResource GetWorkingResource() const { return WorkingResource; }

	/** One step of the gather loop. Tick calls it on the server; tests call it directly. */
	void StepGather(float DeltaSeconds);

	int32 GetCarryCapacity() const { return CarryCapacity; }
	float GetGatherSeconds() const { return GatherSeconds; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Economy")
	TObjectPtr<UStaticMeshComponent> PlaceholderBody;

	/** Ring under the worker while it is selected in command view. Local only. */
	UPROPERTY(VisibleAnywhere, Category = "Economy")
	TObjectPtr<UStaticMeshComponent> SelectionRing;

	/** Skinned model and animations (Content/Art/Characters/Worker). Cosmetic only. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UHeroCharacterArtComponent> ArtComponent;

	/** Look for work on its own when idle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy")
	bool bAutoGather = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy")
	EHeroResource PreferredResource = EHeroResource::Wood;

	/** Team used to pick a drop-off and, when no owner was set, to find the owning player. */
	UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly, Category = "Economy")
	uint8 TeamId = 0;

	/** Amount carried per trip. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy")
	int32 CarryCapacity = 10;

	/** Seconds spent at the node to fill one load. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy")
	float GatherSeconds = 3.f;

	/** How close (cm, from the worker to the edge of the target's collision) the worker must be to use a node or drop-off. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy")
	float InteractRange = 150.f;

	/** How close (cm, flat distance) a worker must get to the point of a move order. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy")
	float PointArriveRange = 80.f;

	/** Health a worker restores per second. GUESS. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy")
	float RepairPerSecond = 25.f;

	/** Share of a building's cost that a full repair (from almost nothing) costs. GUESS. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy")
	float RepairCostShare = 0.5f;

	/** How far an idle or redirected worker looks for a new node. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy")
	float SearchRadius = 6000.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Economy")
	EWorkerState WorkerState = EWorkerState::Idle;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Economy")
	FResourceAmount Carried;

private:
	bool IsInRange(const AActor* Target) const;
	void MoveTowards(const AActor* Target);
	void MoveTowardsPoint(const FVector& Goal);
	/** Walks straight at Goal, sidestepping when it stops making progress. No navmesh needed. */
	void SteerTowards(const FVector& Goal);
	void StopMoving();
	void SetWorkerState(EWorkerState NewState);
	bool PickNode();
	void Deliver();

	UPROPERTY()
	TWeakObjectPtr<AHeroRTSPlayerState> OwningPlayer;

	UPROPERTY()
	TWeakObjectPtr<AResourceNode> TargetNode;

	/** Type of the last node worked, so a depleted node is replaced by one of the same kind. */
	EHeroResource WorkingResource = EHeroResource::Wood;

	float GatherTimer = 0.f;

	/** The navmesh refused the last move request (no navmesh yet), so steer in a straight line. */
	bool bSteerDirectly = false;

	TWeakObjectPtr<const AActor> MoveGoal;

	UPROPERTY()
	TWeakObjectPtr<AHeroBuilding> RepairTarget;

	/** Unpaid fractions of wood (X) and stone (Y) owed for repair so far. */
	FVector2D RepairCostCarry = FVector2D::ZeroVector;

	/** Target of OrderMoveTo, and whether the path request for it was made yet. */
	FVector PointGoal = FVector::ZeroVector;
	bool bPointMoveIssued = false;

	/** Steering without a path: time spent not moving, and the sidestep in progress. */
	float StuckTime = 0.f;
	float DetourTime = 0.f;
	float DetourSide = 1.f;
	int32 DetourCount = 0;
	FVector DetourDir = FVector::ZeroVector;
};
