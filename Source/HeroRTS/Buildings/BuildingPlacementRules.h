#pragma once

#include "CoreMinimal.h"
#include "BuildingPlacementRules.generated.h"

class AHeroBuilding;
class AHeroRTSPlayerState;
class UWorld;

/** Why a building can or cannot go somewhere. */
UENUM(BlueprintType)
enum class EBuildingPlaceResult : uint8
{
	Ok,
	InvalidClass,
	/** Milestone 1 allows one town hall per team. */
	TownHallLimit,
	/** Barracks and towers need a standing town hall. */
	NeedsTownHall,
	CannotAfford,
	/** No ground under the spot, or the ground is too uneven. */
	BadGround,
	/** Something is in the way (another building, a unit, a tree, a rock). */
	Blocked,
	NotAllowed,
	/** Decided 2026-12-17: a razed town hall can't be rebuilt (it can be repaired while standing). */
	TownHallLost
};

/** Tuning for placement, read from [/Script/HeroRTS.BuildingPlacementSettings] in DefaultGame.ini. */
UCLASS(Config = Game)
class HERORTS_API UBuildingPlacementSettings : public UObject
{
	GENERATED_BODY()

public:
	UBuildingPlacementSettings();

	/** Building positions snap to this grid, in cm. 0 turns snapping off. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Placement")
	float GridSize = 100.f;

	/** Largest height difference allowed between the centre and corners of a footprint, in cm. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Placement")
	float MaxGroundStep = 80.f;

	/** GUESS: one town hall per team, and other buildings need it standing. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Placement")
	bool bOneTownHallPerTeam = true;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Placement")
	bool bRequireTownHall = true;

	/**
	 * What players may build, in hotkey order (1, 2, 3...). Clients send an index into this list,
	 * never a class, so they can only ask for what the server allows.
	 */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Placement")
	TArray<TSoftClassPtr<AHeroBuilding>> BuildableClasses;
};

/** Placement checks and the server-side placement itself. Shared by the ghost (client) and the server. */
namespace HeroBuildingPlacement
{
	HERORTS_API FVector SnapToGrid(const FVector& Location);
	HERORTS_API float SnapYaw(float Yaw);

	/**
	 * Checks a placement at GroundLocation (where the cursor met the ground) and Yaw.
	 * OutGround receives the ground point the building would stand on.
	 */
	HERORTS_API EBuildingPlaceResult CanPlace(const UWorld* World, const AHeroRTSPlayerState* Player,
		TSubclassOf<AHeroBuilding> BuildingClass, const FVector& GroundLocation, float Yaw, FVector* OutGround = nullptr);

	/** Server only. Checks, pays with TrySpend, then spawns. Returns null and changes nothing on failure. */
	HERORTS_API AHeroBuilding* Place(UWorld* World, AHeroRTSPlayerState* Player,
		TSubclassOf<AHeroBuilding> BuildingClass, const FVector& GroundLocation, float Yaw,
		EBuildingPlaceResult& OutResult);

	HERORTS_API const TCHAR* ResultToString(EBuildingPlaceResult Result);
}
