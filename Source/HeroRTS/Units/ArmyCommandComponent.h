#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "ArmyCommandComponent.generated.h"

class AHeroRTSPlayerState;
class AHeroUnit;
class AHeroWorker;
struct FHitResult;

/**
 * Lives on AHeroPlayerController. Turns command view clicks into selection and orders for the
 * player's army units and workers.
 *
 *   Left click own unit/worker - select it (Shift adds or removes it).
 *   Left drag                  - box select. Army units win: workers are only picked when the
 *                                box holds no army unit (Shift adds to the selection).
 *   Left click anything else   - clear the selection (unless Shift is held).
 *   Right click enemy          - selected units attack it; selected workers walk there.
 *   Right click resource node  - selected workers gather from it; units move there.
 *   Right click damaged own building - selected workers repair it; units move there.
 *   Right click ground         - everyone selected moves there in a loose grid.
 *
 * Selection is local to the player's machine. Orders go to the server in one RPC, which
 * checks the player is in command view and only commands units and workers that player owns.
 */
UCLASS(ClassGroup = (HeroRTS), meta = (BlueprintSpawnableComponent))
class HERORTS_API UArmyCommandComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UArmyCommandComponent();

	// --- Local (owning client) ---

	/** Left click in command view. Returns true if the click selected or deselected a unit. */
	bool HandleSelectClick(const FHitResult& Hit, bool bAdditive);

	/** Right click in command view. Returns true if an order was sent. */
	bool HandleOrderClick(const FHitResult& Hit);

	/** Replaces (or adds to) the selection. Units this player doesn't own are skipped. */
	void SelectUnits(const TArray<AHeroUnit*>& InUnits, bool bAdditive);

	/** Replaces (or adds to) the selection. Workers this player doesn't own are skipped. */
	void SelectWorkers(const TArray<AHeroWorker*>& InWorkers, bool bAdditive);

	/**
	 * Box select: everything of this player's whose feet project inside the screen rectangle
	 * between the two corners (any order). Returns how many were selected.
	 */
	int32 SelectInScreenRect(const FVector2D& CornerA, const FVector2D& CornerB, bool bAdditive);

	/**
	 * Gamepad paint select: adds this player's units and workers whose feet are within Radius
	 * (2D) of Centre. Returns how many were newly added.
	 */
	int32 AddNearGround(const FVector& Centre, float Radius);

	/** After a paint select: if any soldier is selected, drop the workers (same rule as the box). */
	void ApplyPriorityToSelection();

	/** Selects every live army unit this player owns. Returns how many. */
	int32 SelectWholeArmy();

	/** Selects this player's idle workers (none clears nothing). Returns how many. */
	int32 SelectIdleWorkers();

	void ClearSelection();

	/** Live selected units. Dead ones are dropped as they die. */
	TArray<AHeroUnit*> GetSelectedUnits() const;

	/** Live selected workers. */
	TArray<AHeroWorker*> GetSelectedWorkers() const;

	/** True when nothing is selected. */
	bool IsSelectionEmpty() const { return GetSelectedUnits().IsEmpty() && GetSelectedWorkers().IsEmpty(); }

	/**
	 * Box select rule: army units win over workers. Keeps InOutWorkers only when InOutUnits is
	 * empty, so a drag over a battle line doesn't scoop up the workers behind it.
	 */
	static void ApplyBoxPriority(const TArray<AHeroUnit*>& Units, TArray<AHeroWorker*>& InOutWorkers);

	// --- Server ---

	/**
	 * Server: carries out an order for Player. Units Player doesn't own are ignored. If Target
	 * can be attacked the units attack it, otherwise they move to Location.
	 * Returns how many units took the order.
	 */
	static int32 ExecuteOrder(const AHeroRTSPlayerState* Player, const TArray<AHeroUnit*>& InUnits,
		const FVector& Location, AActor* Target, float FormationSpacing);

	/**
	 * Server: carries out an order for Player's workers. A resource node target means gather
	 * from it; anything else means walk to Location (workers never attack).
	 * Returns how many workers took the order.
	 */
	static int32 ExecuteWorkerOrder(const AHeroRTSPlayerState* Player, const TArray<AHeroWorker*>& InWorkers,
		const FVector& Location, AActor* Target, float FormationSpacing);

	/** Keeps only live units owned by Player. */
	static void FilterCommandableUnits(TArray<AHeroUnit*>& InOutUnits, const AHeroRTSPlayerState* Player);

	/** Keeps only workers owned by Player, each once. */
	static void FilterCommandableWorkers(TArray<AHeroWorker*>& InOutWorkers, const AHeroRTSPlayerState* Player);

	/** Offsets for Count units around a point: a centred square grid, Spacing cm apart. */
	static TArray<FVector> ComputeFormationOffsets(int32 Count, float Spacing);

protected:
	UFUNCTION(Server, Reliable)
	void ServerIssueOrder(const TArray<AHeroUnit*>& InUnits, const TArray<AHeroWorker*>& InWorkers,
		FVector_NetQuantize Location, AActor* Target);

	AHeroRTSPlayerState* GetOwnerPlayerState() const;
	void PruneSelection();
	bool IsMine(const AHeroUnit* Unit) const;
	bool IsMine(const AHeroWorker* Worker) const;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AHeroUnit>> Selected;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AHeroWorker>> SelectedWorkers;

	/** Space between units in a move formation, in cm. GUESS. */
	UPROPERTY(EditDefaultsOnly, Category = "Army")
	float FormationSpacing = 160.f;
};
