#include "Progression/HeroRTSProgressionSettings.h"

UHeroRTSProgressionSettings::UHeroRTSProgressionSettings()
{
	// GUESS: five levels, each a little further apart.
	TotalXPForLevel = { 100, 250, 450, 700 };
	// GUESS: about the cost of a handful of buildings, so Age 2 lands mid-match.
	Age2Cost = FResourceAmount(400, 250);
	// GUESS: roughly double Age 2, so Age 3 is a late-match goal.
	Age3Cost = FResourceAmount(800, 600);

	// GUESS: 5000 cm to either side, then behind; the AI base is 3000 cm ahead.
	ExtraPlayerBaseOffsets = { FVector(0.f, 5000.f, 0.f), FVector(0.f, -5000.f, 0.f), FVector(-5500.f, 0.f, 0.f) };

	// GUESS: the town hall (400 wood, 300 stone) plus two workers.
	StartingResources = FResourceAmount(500, 300);

	// GUESS: wood behind the start (away from the enemy), stone to both sides. Same layout the
	// playtest bot used to add by hand.
	auto Node = [](float X, float Y, EHeroResource Type, int32 Amount)
	{
		FStartingResourceNode N;
		N.Offset = FVector2D(X, Y);
		N.Type = Type;
		N.Amount = Amount;
		return N;
	};
	const EHeroResource W = EHeroResource::Wood;
	const EHeroResource S = EHeroResource::Stone;
	StartingResourceNodes = {
		Node(-2300.f, -600.f, W, 1200), Node(-2300.f, -200.f, W, 1200), Node(-2300.f, 200.f, W, 1200),
		Node(-2300.f, 600.f, W, 1200), Node(-2600.f, -350.f, W, 1200), Node(-2600.f, 350.f, W, 1200),
		Node(-1400.f, -1300.f, S, 800), Node(-1000.f, -1300.f, S, 800),
		Node(-1400.f, 1300.f, S, 800), Node(-1000.f, 1300.f, S, 800),
	};
}

int32 UHeroRTSProgressionSettings::LevelForXP(int32 XP, const TArray<int32>& Thresholds)
{
	int32 Level = 1;
	for (const int32 Needed : Thresholds)
	{
		if (XP < Needed)
		{
			break;
		}
		++Level;
	}
	return Level;
}

FResourceAmount UHeroRTSProgressionSettings::GetCostToAdvanceFrom(EFactionAge Age) const
{
	switch (Age)
	{
	case EFactionAge::Age1: return Age2Cost;
	case EFactionAge::Age2: return Age3Cost;
	default: return FResourceAmount();
	}
}

uint8 UHeroRTSProgressionSettings::PickFreeTeam(const TSet<uint8>& Taken)
{
	uint8 Team = 0;
	while (Taken.Contains(Team) && Team < 254)
	{
		++Team;
	}
	return Team;
}

float UHeroRTSProgressionSettings::GetRespawnDelay(int32 HeroLevel) const
{
	const float Delay = HeroRespawnDelay + HeroRespawnDelayPerLevel * (FMath::Max(1, HeroLevel) - 1);
	return MaxHeroRespawnDelay > 0.f ? FMath::Min(Delay, MaxHeroRespawnDelay) : Delay;
}
