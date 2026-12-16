#pragma once

#include "CoreMinimal.h"

class AActor;

/**
 * Friend-or-foe lookup for anything a tower might shoot or a building might be hit by,
 * without a shared header between pieces. Checked in order:
 *   1. a building (AHeroBuilding::GetTeamId), or anything implementing IGenericTeamAgentInterface,
 *   2. a player state, a controller, or a pawn with an AHeroRTSPlayerState,
 *   3. any actor with a numeric UPROPERTY named TeamId (how units are expected to carry it),
 *   4. the actor's Owner chain (a unit owned by a player's controller, a projectile, etc).
 */
namespace HeroBuildingTeams
{
	HERORTS_API bool GetTeamOf(const AActor* Actor, uint8& OutTeam);

	/** True only when both teams are known and differ. */
	HERORTS_API bool AreEnemies(const AActor* A, const AActor* B);
}
