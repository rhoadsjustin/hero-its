#pragma once

#include "CoreMinimal.h"

class AActor;

/**
 * Friend-or-foe checks for units. Teams come from AHeroRTSPlayerState::GetTeamId (the shared
 * contract); anything that implements IGenericTeamAgentInterface (units, AI controllers) also works.
 */
namespace HeroRTSTeams
{
	/** Same value as FGenericTeamId::NoTeam: the actor's team is unknown. */
	constexpr uint8 NoTeam = 255;

	/** Guards that belong to nobody. An enemy of every player, but see MayAutoAttack. */
	constexpr uint8 Neutral = 200;

	/**
	 * The team an actor fights for. Checks, in order: IGenericTeamAgentInterface, a pawn's or
	 * controller's AHeroRTSPlayerState, a player state itself, then the actor's owner and instigator.
	 */
	HERORTS_API uint8 GetTeamOf(const AActor* Actor);

	/** Both teams are known and differ. Used for auto-targeting, so unknown props are left alone. */
	HERORTS_API bool AreEnemies(uint8 TeamA, uint8 TeamB);

	/**
	 * May Attacker pick Target by itself? Enemies may, except around neutral guards: they only take
	 * on players' heroes and soldiers. Workers and the AI faction's waves pass in peace, so the
	 * guards don't fight the match for (or against) anyone.
	 */
	HERORTS_API bool MayAutoAttack(const AActor* Attacker, const AActor* Target);

	/**
	 * May a unit on UnitTeam be ordered to attack Target? Yes unless Target is on the same team
	 * or can't be damaged. Targets with no team (dummies, stand-ins) may be attacked on order.
	 */
	HERORTS_API bool CanAttack(uint8 UnitTeam, const AActor* Target);
}
