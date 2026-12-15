#include "Game/HeroRTSGameState.h"

#include "Net/UnrealNetwork.h"

void AHeroRTSGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AHeroRTSGameState, TeamOutcomes);
	DOREPLIFETIME(AHeroRTSGameState, WinningTeam);
}

void AHeroRTSGameState::SetMatchOutcome(const TArray<FHeroRTSTeamOutcome>& InTeams, int32 InWinningTeam)
{
	if (!HasAuthority())
	{
		return;
	}
	TeamOutcomes = InTeams;
	WinningTeam = InWinningTeam;
	ForceNetUpdate();
	OnMatchStateChanged.Broadcast(this);
}
