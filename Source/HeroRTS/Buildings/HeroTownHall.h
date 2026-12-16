#pragma once

#include "CoreMinimal.h"
#include "Buildings/HeroBuilding.h"
#include "HeroTownHall.generated.h"

class UResourceDropOffComponent;

/**
 * The faction's heart. Workers drop resources here (economy piece), the hero respawns here while
 * it stands, and razing the enemy's is half the win condition (progression piece). Both of those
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

protected:
	virtual void BeginPlay() override;
	virtual void HandleDestroyedOnServer() override;

	/** Workers of this team deliver wood and stone here (Economy/). */
	UPROPERTY(VisibleAnywhere, Category = "Town Hall")
	TObjectPtr<UResourceDropOffComponent> DropOff;
};
