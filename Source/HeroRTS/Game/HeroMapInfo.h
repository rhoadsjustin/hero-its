#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "HeroMapInfo.generated.h"

/**
 * One per hand-built map: facts about the level that code on the server and every client needs.
 * Its location is the map's centre. The actor tags below mark places without needing a class each.
 */
UCLASS()
class HERORTS_API AHeroMapInfo : public AInfo
{
	GENERATED_BODY()

public:
	/** On a TargetPoint: where the AI faction's town hall goes, facing the way its hero stands guard. */
	static const FName EnemyBaseTag;
	/** On TargetPoints: where the training dummies go. */
	static const FName TrainingDummyTag;
	/** On TargetPoints: open ground away from the bases, for guarded gear. */
	static const FName GearSpotTag;

	/** The level's info actor, or null on a map without one (the engine's template map). */
	static AHeroMapInfo* Get(const UWorld* World);

	/** Actors in the level carrying Tag, in a stable order. */
	static TArray<AActor*> FindMarkers(const UWorld* World, FName Tag);

	/** Point pulled back inside the play area. Z is kept. */
	FVector ClampToPlayArea(const FVector& Point) const;

	/** Distance from the centre to the edge of the play area, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map", meta = (ClampMin = "1000"))
	float PlayRadius = 11800.f;

	/** The map's name as players see it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Map")
	FText DisplayName;
};
