#include "Progression/HeroRTSMatchOutcome.h"

FHeroRTSTeamOutcome& FHeroRTSMatchOutcome::FindOrAdd(uint8 TeamId)
{
	for (FHeroRTSTeamOutcome& Team : Teams)
	{
		if (Team.TeamId == TeamId)
		{
			return Team;
		}
	}
	FHeroRTSTeamOutcome& Added = Teams.AddDefaulted_GetRef();
	Added.TeamId = TeamId;
	return Added;
}

const FHeroRTSTeamOutcome* FHeroRTSMatchOutcome::Find(uint8 TeamId) const
{
	return Teams.FindByPredicate([TeamId](const FHeroRTSTeamOutcome& Team) { return Team.TeamId == TeamId; });
}

void FHeroRTSMatchOutcome::UpdateElimination(FHeroRTSTeamOutcome& Team)
{
	// Once out, always out: a rebuilt town hall does not bring a team back (town hall rebuilding is open).
	Team.bEliminated = Team.bEliminated || (Team.IsTownHallRazed() && !Team.bHeroAlive);
}

void FHeroRTSMatchOutcome::TownHallBuilt(uint8 TeamId)
{
	FHeroRTSTeamOutcome& Team = FindOrAdd(TeamId);
	++Team.TownHallsStanding;
	Team.bHadTownHall = true;
}

bool FHeroRTSMatchOutcome::TownHallDestroyed(uint8 TeamId)
{
	FHeroRTSTeamOutcome& Team = FindOrAdd(TeamId);
	if (Team.TownHallsStanding <= 0)
	{
		return false;
	}
	--Team.TownHallsStanding;
	// GUESS: a hero who is already dead when the last town hall falls has no respawn left.
	UpdateElimination(Team);
	return Team.TownHallsStanding == 0;
}

bool FHeroRTSMatchOutcome::HeroDied(uint8 TeamId)
{
	FHeroRTSTeamOutcome& Team = FindOrAdd(TeamId);
	Team.bHeroAlive = false;
	UpdateElimination(Team);
	return CanRespawn(TeamId);
}

void FHeroRTSMatchOutcome::HeroRespawned(uint8 TeamId)
{
	FHeroRTSTeamOutcome& Team = FindOrAdd(TeamId);
	if (!Team.bEliminated)
	{
		Team.bHeroAlive = true;
	}
}

bool FHeroRTSMatchOutcome::CanRespawn(uint8 TeamId) const
{
	const FHeroRTSTeamOutcome* Team = Find(TeamId);
	return !Team || (!Team->bEliminated && !Team->IsTownHallRazed());
}

bool FHeroRTSMatchOutcome::IsEliminated(uint8 TeamId) const
{
	const FHeroRTSTeamOutcome* Team = Find(TeamId);
	return Team && Team->bEliminated;
}

int32 FHeroRTSMatchOutcome::GetWinningTeam() const
{
	if (Teams.Num() < 2)
	{
		return INDEX_NONE;
	}
	int32 Winner = INDEX_NONE;
	for (const FHeroRTSTeamOutcome& Team : Teams)
	{
		if (!Team.bEliminated)
		{
			if (Winner != INDEX_NONE)
			{
				return INDEX_NONE;
			}
			Winner = Team.TeamId;
		}
	}
	return Winner;
}
