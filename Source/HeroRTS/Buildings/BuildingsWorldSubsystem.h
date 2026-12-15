#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BuildingsWorldSubsystem.generated.h"

class AGameModeBase;
class APlayerController;

/**
 * Server side. Gives every player controller a UBuildingPlacementComponent when the player
 * logs in, so building placement plugs in without edits to Player/ (owned by another piece).
 * The component replicates to the owning client.
 *
 * NOTE: once the swarm settles, adding the component in AHeroPlayerController's constructor
 * would be simpler; this subsystem can then go.
 */
UCLASS()
class HERORTS_API UBuildingsWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Adds the component if the controller lacks it. Returns the component. */
	static class UBuildingPlacementComponent* EnsurePlacementComponent(APlayerController* PC);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	void HandlePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer);

	FDelegateHandle PostLoginHandle;
};
