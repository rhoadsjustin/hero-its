#include "Abilities/WarlordCombatSettings.h"

UWarlordCombatSettings::UWarlordCombatSettings()
{
	Age1Weapon.DisplayName = NSLOCTEXT("Warlord", "Age1Weapon", "Iron Sword and Round Shield");
	Age1Weapon.ComboDamage = {40.f, 40.f, 60.f};
	Age1Weapon.SwingInterval = 0.45f;
	Age1Weapon.ComboWindow = 1.0f;
	Age1Weapon.Range = 200.f;
	Age1Weapon.ArcDegrees = 90.f;
	Age1Weapon.MaxTargets = 1;
	Age1Weapon.BuildingDamageMultiplier = 0.3f;

	Age2Weapon.DisplayName = NSLOCTEXT("Warlord", "Age2Weapon", "Steel War Axe and Kite Shield");
	Age2Weapon.ComboDamage = {55.f, 55.f, 85.f};
	Age2Weapon.SwingInterval = 0.6f;
	Age2Weapon.ComboWindow = 1.2f;
	Age2Weapon.Range = 230.f;
	Age2Weapon.ArcDegrees = 150.f;
	Age2Weapon.MaxTargets = 4;
	Age2Weapon.BuildingDamageMultiplier = 0.3f;
}

const FWarlordWeaponStats& UWarlordCombatSettings::GetWeaponForAge(EFactionAge Age) const
{
	return Age == EFactionAge::Age1 ? Age1Weapon : Age2Weapon;
}
