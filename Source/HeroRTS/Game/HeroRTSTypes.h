#pragma once

#include "CoreMinimal.h"
#include "HeroRTSTypes.generated.h"

/** Which of the two views a player is in. Both are modes of the same match. */
UENUM(BlueprintType)
enum class EHeroViewMode : uint8
{
	/** Playing the hero directly, camera behind the hero. */
	ThirdPerson,
	/** Top-down camera for orders, building placement and base management. */
	Command
};

/** Gatherable resources. Milestone 1 has only wood and stone; later ages may add more. */
UENUM(BlueprintType)
enum class EHeroResource : uint8
{
	Wood,
	Stone
};

/** Faction technology age. Bought with resources; unlocks buildings, units and hero weapons. */
UENUM(BlueprintType)
enum class EFactionAge : uint8
{
	Age1,
	Age2,
	Age3
};

/** A price or a gathered amount, in every resource. Used by buildings, units and ages alike. */
USTRUCT(BlueprintType)
struct HERORTS_API FResourceAmount
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resources", meta = (ClampMin = "0"))
	int32 Wood = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resources", meta = (ClampMin = "0"))
	int32 Stone = 0;

	FResourceAmount() = default;
	FResourceAmount(int32 InWood, int32 InStone) : Wood(InWood), Stone(InStone) {}

	int32 Get(EHeroResource Type) const { return Type == EHeroResource::Wood ? Wood : Stone; }
	bool CoveredBy(const FResourceAmount& Available) const { return Available.Wood >= Wood && Available.Stone >= Stone; }
};

