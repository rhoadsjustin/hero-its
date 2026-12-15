#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Game/HeroRTSTypes.h"
#include "HeroRTSPlayerState.generated.h"

/**
 * Replicated, per-player state. Later home of wood, stone, faction age and hero level.
 * Only the server writes to it; clients react through OnRep functions.
 */
UCLASS()
class HERORTS_API AHeroRTSPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AHeroRTSPlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "View Mode")
	EHeroViewMode GetViewMode() const { return ViewMode; }

	/** Server only. Sets the view mode and tells the owning player's controller. */
	void SetViewMode(EHeroViewMode NewMode);

protected:
	/**
	 * Replicated to everyone, not just the owner. GUESS: other players (and later the AI)
	 * may want to know an enemy hero is "in command view" and so not steering their hero.
	 */
	UPROPERTY(ReplicatedUsing = OnRep_ViewMode, BlueprintReadOnly, Category = "View Mode")
	EHeroViewMode ViewMode = EHeroViewMode::ThirdPerson;

	UFUNCTION()
	void OnRep_ViewMode();

	void NotifyOwningController();
};
