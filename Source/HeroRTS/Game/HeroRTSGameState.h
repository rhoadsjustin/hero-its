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

	/** Server only. */
	void SetMatchOutcome(const TArray<FHeroRTSTeamOutcome>& InTeams, int32 InWinningTeam);

	/** Fires on the server and clients when team status or the winner changes. */
	FOnHeroRTSMatchStateChanged OnMatchStateChanged;

protected:
	UPROPERTY(ReplicatedUsing = OnRep_MatchOutcome, BlueprintReadOnly, Category = "Match")
	TArray<FHeroRTSTeamOutcome> TeamOutcomes;

	UPROPERTY(ReplicatedUsing = OnRep_MatchOutcome, BlueprintReadOnly, Category = "Match")
	int32 WinningTeam = INDEX_NONE;

	UFUNCTION()
	void OnRep_MatchOutcome() { OnMatchStateChanged.Broadcast(this); }
};
