#include "Feedback/HeroVitals.h"

#include "Buildings/HeroBuilding.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Hero/HeroCharacter.h"
#include "Progression/ProgressionStandIns.h"
#include "Units/HeroUnit.h"

bool FHeroVitals::Read(const AActor* Actor, FHeroVitals& Out)
{
	if (!IsValid(Actor))
	{
		return false;
	}
	Out = FHeroVitals();
	if (const AHeroUnit* Unit = Cast<AHeroUnit>(Actor))
	{
		Out.Health = Unit->GetHealth();
		Out.MaxHealth = Unit->GetMaxHealth();
		Out.TeamId = Unit->GetTeamId();
		Out.bDead = Unit->IsDead();
		return true;
	}
	if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(Actor))
	{
		Out.Health = Hero->GetHealth();
		Out.MaxHealth = Hero->GetMaxHealth();
		Out.TeamId = Hero->GetGenericTeamId().GetId();
		Out.bDead = Hero->IsDead();
		Out.bHero = true;
		Out.HalfHeight = 105.f;
		return true;
	}
	if (const AHeroBuilding* Building = Cast<AHeroBuilding>(Actor))
	{
		Out.Health = Building->GetHealth();
		Out.MaxHealth = Building->GetMaxHealth();
		Out.TeamId = Building->GetTeamId();
		Out.bDead = Building->IsDestroyed();
		Out.bBuilding = true;
		Out.HalfHeight = AHeroBuilding::GetFootprintOf(Building->GetClass()).Z;
		return true;
	}
	if (const AProgressionStandIn* StandIn = Cast<AProgressionStandIn>(Actor))
	{
		Out.Health = StandIn->GetHealth();
		Out.MaxHealth = StandIn->GetMaxHealth();
		Out.TeamId = StandIn->GetTeamId();
		Out.bDead = StandIn->IsDead();
		Out.bBuilding = StandIn->IsA<AEnemyTownHallStandIn>();
		Out.bHero = StandIn->IsA<AEnemyHeroStandIn>();
		Out.bDummy = StandIn->IsA<ATargetDummy>();
		Out.HalfHeight = Out.bBuilding ? 350.f : 105.f;
		return true;
	}
	return false;
}

void FHeroVitals::ForEach(const UWorld* World, TFunctionRef<void(AActor*, const FHeroVitals&)> Visit)
{
	if (!World)
	{
		return;
	}
	auto VisitAll = [&Visit](auto&& It)
	{
		for (; It; ++It)
		{
			FHeroVitals Vitals;
			if (Read(*It, Vitals))
			{
				Visit(*It, Vitals);
			}
		}
	};
	VisitAll(TActorIterator<AHeroUnit>(World));
	VisitAll(TActorIterator<AHeroCharacter>(World));
	VisitAll(TActorIterator<AHeroBuilding>(World));
	VisitAll(TActorIterator<AProgressionStandIn>(World));
}
