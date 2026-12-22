#include "Game/HeroRTSGameState.h"

#include "Net/UnrealNetwork.h"

void AHeroRTSGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AHeroRTSGameState, TeamOutcomes);
	DOREPLIFETIME(AHeroRTSGameState, WinningTeam);
	DOREPLIFETIME(AHeroRTSGameState, bWaitingToStart);
	DOREPLIFETIME(AHeroRTSGameState, MatchStartServerTime);
	DOREPLIFETIME(AHeroRTSGameState, MatchEndServerTime);
}

bool AHeroRTSGameState::IsTownHallLost(uint8 Team) const
{
	for (const FHeroRTSTeamOutcome& Outcome : TeamOutcomes)
	{
		if (Outcome.TeamId == Team)
		{
			return Outcome.IsTownHallRazed();
		}
	}
	return false;
}

float AHeroRTSGameState::ComputeElapsed(float Start, float End, float Now)
{
	if (Start < 0.f)
	{
		return 0.f;
	}
	return FMath::Max(0.f, (End >= 0.f ? End : Now) - Start);
}

float AHeroRTSGameState::GetMatchElapsedSeconds() const
{
	return ComputeElapsed(MatchStartServerTime, MatchEndServerTime, GetServerWorldTimeSeconds());
}

void AHeroRTSGameState::MarkMatchStarted()
{
	if (HasAuthority())
	{
		MatchStartServerTime = GetServerWorldTimeSeconds();
		MatchEndServerTime = -1.f;
	}
}

void AHeroRTSGameState::MarkMatchEnded()
{
	if (HasAuthority() && MatchEndServerTime < 0.f)
	{
		MatchEndServerTime = GetServerWorldTimeSeconds();
	}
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
