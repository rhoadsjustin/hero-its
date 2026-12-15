#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "ArmyCommandComponent.generated.h"

class AHeroRTSPlayerState;
class AHeroUnit;
struct FHitResult;

/**
 * Lives on AHeroPlayerController. Turns command view clicks into army selection and orders.
 *
 *   Left click own unit      - select it (Shift adds or removes it).
 *   Left click anything else - clear the selection (unless Shift is held).
 *   Right click enemy        - selected units attack it.
 *   Right click ground       - selected units move there in a loose grid.
 *
 * Selection is local to the player's machine. Orders go to the server in one RPC, which
 * checks the player is in command view and only commands units that player owns.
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

	void ClearSelection();

	/** Live selected units. Dead ones are dropped as they die. */
	TArray<AHeroUnit*> GetSelectedUnits() const;

	// --- Server ---

	/**
	 * Server: carries out an order for Player. Units Player doesn't own are ignored. If Target
	 * can be attacked the units attack it, otherwise they move to Location.
	 * Returns how many units took the order.
	 */
	static int32 ExecuteOrder(const AHeroRTSPlayerState* Player, const TArray<AHeroUnit*>& InUnits,
		const FVector& Location, AActor* Target, float FormationSpacing);

	/** Keeps only live units owned by Player. */
	static void FilterCommandableUnits(TArray<AHeroUnit*>& InOutUnits, const AHeroRTSPlayerState* Player);

	/** Offsets for Count units around a point: a centred square grid, Spacing cm apart. */
	static TArray<FVector> ComputeFormationOffsets(int32 Count, float Spacing);

protected:
	UFUNCTION(Server, Reliable)
	void ServerIssueOrder(const TArray<AHeroUnit*>& InUnits, FVector_NetQuantize Location, AActor* Target);

	AHeroRTSPlayerState* GetOwnerPlayerState() const;
	void PruneSelection();

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<AHeroUnit>> Selected;

	/** Space between units in a move formation, in cm. GUESS. */
	UPROPERTY(EditDefaultsOnly, Category = "Army")
	float FormationSpacing = 160.f;
};
