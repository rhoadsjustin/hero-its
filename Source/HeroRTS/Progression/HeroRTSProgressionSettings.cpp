#include "Progression/HeroRTSProgressionSettings.h"

UHeroRTSProgressionSettings::UHeroRTSProgressionSettings()
{
	// GUESS: five levels, each a little further apart.
	TotalXPForLevel = { 100, 250, 450, 700 };
	// GUESS: about the cost of a handful of buildings, so Age 2 lands mid-match.
	Age2Cost = FResourceAmount(400, 250);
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
