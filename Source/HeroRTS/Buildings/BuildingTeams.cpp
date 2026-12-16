#include "Buildings/BuildingTeams.h"

#include "Buildings/HeroBuilding.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GenericTeamAgentInterface.h"
#include "UObject/UnrealType.h"

namespace HeroBuildingTeams
{
	static bool GetDirectTeam(const AActor* Actor, uint8& OutTeam)
	{
		if (const AHeroBuilding* Building = Cast<AHeroBuilding>(Actor))
		{
			OutTeam = Building->GetTeamId();
			return true;
		}

		// Units and the hero may use the engine's team interface; 255 means "no team".
		if (const IGenericTeamAgentInterface* Agent = Cast<const IGenericTeamAgentInterface>(Actor))
		{
			const FGenericTeamId Id = Agent->GetGenericTeamId();
			if (Id != FGenericTeamId::NoTeam)
			{
				OutTeam = Id.GetId();
				return true;
			}
		}

		const AHeroRTSPlayerState* PS = Cast<AHeroRTSPlayerState>(Actor);
		if (!PS)
		{
			if (const AController* Controller = Cast<AController>(Actor))
			{
				PS = Controller->GetPlayerState<AHeroRTSPlayerState>();
			}
			else if (const APawn* Pawn = Cast<APawn>(Actor))
			{
				PS = Pawn->GetPlayerState<AHeroRTSPlayerState>();
				// An AI unit: its controller may carry the team (IGenericTeamAgentInterface).
				if (!PS && Pawn->GetController() && GetDirectTeam(Pawn->GetController(), OutTeam))
				{
					return true;
				}
			}
		}
		if (PS)
		{
			OutTeam = PS->GetTeamId();
			return true;
		}

		static const FName TeamIdName(TEXT("TeamId"));
		if (const FNumericProperty* Prop = FindFProperty<FNumericProperty>(Actor->GetClass(), TeamIdName))
		{
			if (Prop->IsInteger())
			{
				OutTeam = static_cast<uint8>(Prop->GetSignedIntPropertyValue(Prop->ContainerPtrToValuePtr<void>(Actor)));
				return true;
			}
		}
		return false;
	}

	bool GetTeamOf(const AActor* Actor, uint8& OutTeam)
	{
		// The Owner chain is short in practice; the cap guards against odd setups.
		for (int32 Depth = 0; Actor && Depth < 6; ++Depth, Actor = Actor->GetOwner())
		{
			if (GetDirectTeam(Actor, OutTeam))
			{
				return true;
			}
		}
		return false;
	}

	bool AreEnemies(const AActor* A, const AActor* B)
	{
		uint8 TeamA = 0;
		uint8 TeamB = 0;
		return GetTeamOf(A, TeamA) && GetTeamOf(B, TeamB) && TeamA != TeamB;
	}
}
