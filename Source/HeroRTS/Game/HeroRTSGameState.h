#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "Progression/HeroRTSMatchOutcome.h"
#include "HeroRTSGameState.generated.h"

class AHeroRTSGameState;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnHeroRTSMatchStateChanged, AHeroRTSGameState*);

/**
 * Replicated, match-wide state that every client may read: each team's town hall and hero
 * status, and the winner once there is one. Only AHeroRTSGameMode writes it.
 */
UCLASS()
class HERORTS_API AHeroRTSGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The winning team, or INDEX_NONE while the match is on. */
	UFUNCTION(BlueprintPure, Category = "Match")
	int32 GetWinningTeam() const { return WinningTeam; }

	UFUNCTION(BlueprintPure, Category = "Match")
	bool IsMatchWon() const { return WinningTeam != INDEX_NONE; }

	const TArray<FHeroRTSTeamOutcome>& GetTeamOutcomes() const { return TeamOutcomes; }

	/** True once Team had a town hall and has none standing. It can't build another. */
	bool IsTownHallLost(uint8 Team) const;

	/** Seconds of match time so far; stops counting when the match is won. 0 before it starts. */
	UFUNCTION(BlueprintPure, Category = "Match")
	float GetMatchElapsedSeconds() const;

	/** True while the start screen is up and the match has not begun (single-player only). */
	UFUNCTION(BlueprintPure, Category = "Match")
	bool IsWaitingToStart() const { return bWaitingToStart; }

	/** Server only. */
	void SetWaitingToStart(bool bWaiting) { bWaitingToStart = bWaiting; }

	/** Server only. Start and end of the match clock, in server world time. */
	void MarkMatchStarted();
	void MarkMatchEnded();

	/** Elapsed match time from the clock's start and end, where End < 0 means still running. */
	static float ComputeElapsed(float Start, float End, float Now);

	/** Server only. */
	void SetMatchOutcome(const TArray<FHeroRTSTeamOutcome>& InTeams, int32 InWinningTeam);

	/** Fires on the server and clients when team status or the winner changes. */
	FOnHeroRTSMatchStateChanged OnMatchStateChanged;

protected:
	UPROPERTY(ReplicatedUsing = OnRep_MatchOutcome, BlueprintReadOnly, Category = "Match")
	TArray<FHeroRTSTeamOutcome> TeamOutcomes;

	UPROPERTY(ReplicatedUsing = OnRep_MatchOutcome, BlueprintReadOnly, Category = "Match")
	int32 WinningTeam = INDEX_NONE;

	UPROPERTY(Replicated)
	bool bWaitingToStart = false;

	UPROPERTY(Replicated)
	float MatchStartServerTime = -1.f;

	UPROPERTY(Replicated)
	float MatchEndServerTime = -1.f;

	UFUNCTION()
	void OnRep_MatchOutcome() { OnMatchStateChanged.Broadcast(this); }
};
