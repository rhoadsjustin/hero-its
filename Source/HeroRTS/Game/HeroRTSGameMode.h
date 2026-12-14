#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Game/HeroRTSTypes.h"
#include "HeroRTSGameMode.generated.h"

class AHeroPlayerController;

/**
 * The rules of the match. Exists only on the server (or the listen-server host in single-player),
 * so every rule check that matters for fairness lives here or is called from here.
 */
UCLASS(Config = Game)
class HERORTS_API AHeroRTSGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AHeroRTSGameMode();

	/**
	 * Server: may this player switch to NewMode right now?
	 * Milestone 1 always says yes while the player has a hero. Later rules (for example
	 * "no command view while dead" or a switch cooldown) go here.
	 */
	virtual bool CanChangeViewMode(const AHeroPlayerController* Controller, EHeroViewMode NewMode) const;

	/** Server: called after a player's view mode changed. Applies rule side effects. */
	virtual void OnViewModeChanged(AHeroPlayerController* Controller, EHeroViewMode NewMode);

protected:
	/**
	 * GUESS: the hero stands still (stops moving) while its player is in command view.
	 * The handoff doesn't say whether the hero should keep acting, e.g. auto-attack, meanwhile.
	 */
	UPROPERTY(Config, EditDefaultsOnly, Category = "View Mode")
	bool bStopHeroOnEnterCommandView = true;
};
