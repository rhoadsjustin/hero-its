#pragma once

#include "CoreMinimal.h"
#include "HeroRTSMatchOutcome.generated.h"

/** Where one team stands in the win race. Replicated in AHeroRTSGameState for the HUD. */
USTRUCT(BlueprintType)
struct HERORTS_API FHeroRTSTeamOutcome
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Match")
	uint8 TeamId = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Match")
	int32 TownHallsStanding = 0;

	/** True once the team has had a town hall. A team that never built one is not "razed". */
	UPROPERTY(BlueprintReadOnly, Category = "Match")
	bool bHadTownHall = false;

	UPROPERTY(BlueprintReadOnly, Category = "Match")
	bool bHeroAlive = true;

	/** Town hall razed and hero dead: the team is out. */
	UPROPERTY(BlueprintReadOnly, Category = "Match")
	bool bEliminated = false;

	bool IsTownHallRazed() const { return bHadTownHall && TownHallsStanding <= 0; }
};

/**
 * The win rule as plain bookkeeping, with no actors, so it can be tested on its own.
 * The hero respawns while its team's town hall stands. A team is out when its town hall is razed
 * and its hero is dead. The last team not out wins.
 */
struct HERORTS_API FHeroRTSMatchOutcome
{
	/** Adds a team that takes part. Safe to call more than once. */
	void AddTeam(uint8 TeamId) { FindOrAdd(TeamId); }

	void TownHallBuilt(uint8 TeamId);

	/** Returns true if that was the team's last standing town hall. */
	bool TownHallDestroyed(uint8 TeamId);

	/** Records the hero's death. Returns true if the hero may respawn. */
	bool HeroDied(uint8 TeamId);

	void HeroRespawned(uint8 TeamId);

	/**
	 * A hero respawns while a town hall stands. GUESS: a team that has not built its first town
	 * hall yet also respawns, so an early death before building does not end the match.
	 */
	bool CanRespawn(uint8 TeamId) const;

	bool IsEliminated(uint8 TeamId) const;

	/** The one team left once at least two took part and all others are out; INDEX_NONE before. */
	int32 GetWinningTeam() const;

	const TArray<FHeroRTSTeamOutcome>& GetTeams() const { return Teams; }

private:
	FHeroRTSTeamOutcome& FindOrAdd(uint8 TeamId);
	const FHeroRTSTeamOutcome* Find(uint8 TeamId) const;
	static void UpdateElimination(FHeroRTSTeamOutcome& Team);

	TArray<FHeroRTSTeamOutcome> Teams;
};
