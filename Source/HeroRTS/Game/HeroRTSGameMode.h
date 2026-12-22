#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Game/HeroRTSTypes.h"
#include "Progression/HeroRTSMatchOutcome.h"
#include "HeroRTSGameMode.generated.h"

class AHeroPlayerController;
class AHeroRTSPlayerState;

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

	// --- Kills, XP, respawn and the win check ---

	/**
	 * Server. Every damageable actor (hero, unit, building, dummy) calls this once, when its
	 * health reaches zero. Killer is the EventInstigator from TakeDamage and may be null.
	 * Gives the killing player XP, handles hero death and respawn, town hall loss, and the win check.
	 */
	virtual void ReportKill(AActor* Victim, AController* Killer);

	/** Server. A town hall that keeps its team's hero respawning. Call when it is finished building. */
	void RegisterTownHall(AActor* TownHall, uint8 TeamId);

	/** Server. Marks Hero as its team's hero. Player heroes are registered automatically on spawn. */
	void RegisterHero(AActor* Hero, uint8 TeamId, AController* HeroController);

	/** Whether a team's hero would respawn if it died now. */
	bool CanTeamRespawnHero(uint8 TeamId) const { return Outcome.CanRespawn(TeamId); }

	/** XP the killer of Victim earns, from UHeroRTSProgressionSettings. */
	int32 GetXPForKill(const AActor* Victim) const;

	bool IsMatchOver() const { return bMatchOver; }

	// --- Pause and restart ---

	/**
	 * GUESS: pausing is for single-player only (one human player), and not once the match is over.
	 * Multiplayer pause is a later design call.
	 */
	static bool IsPauseAllowed(int32 HumanPlayers, bool bInMatchOver) { return HumanPlayers <= 1 && !bInMatchOver; }

	/** Restart is allowed once the match is over, or at any time in single-player (from the pause menu). */
	static bool IsRestartAllowed(int32 HumanPlayers, bool bInMatchOver) { return bInMatchOver || HumanPlayers <= 1; }

	/** Server: pauses or resumes for Requester, if the rules allow it. Returns true if the state changed. */
	bool RequestPause(APlayerController* Requester, bool bPause);

	/**
	 * Whether a match opens on the start screen: single-player only, and never for the scripted
	 * runs (playtest bot, network check, art showcase) or after a restart. CommandLine may force it
	 * with -HeroStartScreen or skip it with -HeroSkipStart.
	 */
	static bool WantsStartScreen(const TCHAR* CommandLine, bool bStandalone, bool bRestarted);

	/** Server: reloads the map for a fresh match, if the rules allow it. Returns true if it started. */
	bool RequestRestart(APlayerController* Requester);

	/** Human players in the match. */
	int32 GetHumanPlayerCount() const;

	/** The player credited with a kill by Killer: a player's controller, or the owner of the unit that struck. */
	static AHeroRTSPlayerState* ResolveKillerPlayer(AController* Killer);

protected:
	virtual void StartPlay() override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
	virtual void SetPlayerDefaults(APawn* PlayerPawn) override;

	/** Holds the match, paused, until the player leaves the start screen. */
	void ShowStartScreen();

	void AwardKillXP(AActor* Victim, AController* Killer);
	void RecordKillStats(AActor* Victim, AController* Killer);
	void HandleHeroDeath(AActor* Hero, uint8 TeamId, AController* HeroController);
	void RespawnPlayerHero(TWeakObjectPtr<AController> HeroController, uint8 TeamId);
	bool FindRespawnTransform(uint8 TeamId, FTransform& OutTransform) const;
	void CheckForWinner();
	void SpawnStandInsIfMissing();
	void SpawnResourceNodesIfMissing();
	/** Guarded gear chests, on the map's tagged spots or the fallback ones (Gear/). */
	void SpawnGear();
	/** Lays StartingResourceNodes out around Origin, Forward pointing away from the woods. Returns the total. */
	FResourceAmount SpawnResourceNodesAround(const FVector& Origin, const FVector& Forward);

	/** Server: gives a joining player a team. See UHeroRTSProgressionSettings::bEachPlayerOwnTeam. */
	void AssignTeam(AHeroRTSPlayerState* NewPlayer);

	/** Server: the base spot for the Nth human (1 = the first), found once per player and kept. */
	bool FindPlayerBase(int32 PlayerNumber, FTransform& OutTransform);

	virtual void RestartPlayer(AController* NewPlayer) override;

	/** Join order of each human's team (first human = 1). */
	TMap<uint8, int32> PlayerNumberByTeam;
	TMap<int32, FTransform> PlayerBases;
	bool bLaidOutStartingNodes = false;
	void SpawnEnemyCommander(class AProgressionStandIn* EnemyTownHall);

	/** Fallback for heroes and town halls that are destroyed without a ReportKill call. */
	UFUNCTION()
	void HandleTrackedActorDestroyed(AActor* DestroyedActor);

	struct FTrackedHero
	{
		uint8 TeamId = 0;
		TWeakObjectPtr<AController> Controller;
	};

	FHeroRTSMatchOutcome Outcome;
	TMap<TWeakObjectPtr<AActor>, FTrackedHero> LivingHeroes;
	TMap<TWeakObjectPtr<AActor>, uint8> StandingTownHalls;
	bool bMatchOver = false;

	/**
	 * GUESS: the hero stands still (stops moving) while its player is in command view.
	 * The handoff doesn't say whether the hero should keep acting, e.g. auto-attack, meanwhile.
	 */
	UPROPERTY(Config, EditDefaultsOnly, Category = "View Mode")
	bool bStopHeroOnEnterCommandView = true;
};
