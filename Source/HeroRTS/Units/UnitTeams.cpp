#include "Units/UnitTeams.h"

#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GenericTeamAgentInterface.h"

namespace HeroRTSTeams
{
	static uint8 GetTeamOfImpl(const AActor* Actor, int32 Depth)
	{
		if (!Actor || Depth > 3)
		{
			return NoTeam;
		}

		if (const IGenericTeamAgentInterface* Agent = Cast<const IGenericTeamAgentInterface>(Actor))
		{
			const uint8 Id = Agent->GetGenericTeamId().GetId();
			if (Id != NoTeam)
			{
				return Id;
			}
		}

		if (const AHeroRTSPlayerState* PS = Cast<AHeroRTSPlayerState>(Actor))
		{
			return PS->GetTeamId();
		}

		if (const APawn* Pawn = Cast<APawn>(Actor))
		{
			if (const AHeroRTSPlayerState* PS = Pawn->GetPlayerState<AHeroRTSPlayerState>())
			{
				return PS->GetTeamId();
			}
		}

		if (const AController* Controller = Cast<AController>(Actor))
		{
			if (const AHeroRTSPlayerState* PS = Controller->GetPlayerState<AHeroRTSPlayerState>())
			{
				return PS->GetTeamId();
			}
			if (const APawn* Pawn = Controller->GetPawn())
			{
				return GetTeamOfImpl(Pawn, Depth + 1);
			}
		}

		// Projectiles, buildings and the like: whoever owns or fired them.
		const uint8 FromOwner = GetTeamOfImpl(Actor->GetOwner(), Depth + 1);
		if (FromOwner != NoTeam)
		{
			return FromOwner;
		}
		return GetTeamOfImpl(Actor->GetInstigator(), Depth + 1);
	}

	uint8 GetTeamOf(const AActor* Actor)
	{
		return GetTeamOfImpl(Actor, 0);
	}

	bool AreEnemies(uint8 TeamA, uint8 TeamB)
	{
		return TeamA != NoTeam && TeamB != NoTeam && TeamA != TeamB;
	}

	bool CanAttack(uint8 UnitTeam, const AActor* Target)
	{
		if (!IsValid(Target) || Target->IsActorBeingDestroyed() || !Target->CanBeDamaged())
		{
			return false;
		}
		const uint8 TargetTeam = GetTeamOf(Target);
		return TargetTeam == NoTeam || TargetTeam != UnitTeam;
	}
}
