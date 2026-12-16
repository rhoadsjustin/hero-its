#include "Abilities/WarlordCombatSettings.h"

#include "Engine/StaticMesh.h"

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
	Age1Weapon.WeaponMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Weapons/SM_IronSword.SM_IronSword")));
	Age1Weapon.ShieldMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Weapons/SM_RoundShield.SM_RoundShield")));

	Age2Weapon.DisplayName = NSLOCTEXT("Warlord", "Age2Weapon", "Steel War Axe and Kite Shield");
	Age2Weapon.ComboDamage = {55.f, 55.f, 85.f};
	Age2Weapon.SwingInterval = 0.6f;
	Age2Weapon.ComboWindow = 1.2f;
	Age2Weapon.Range = 230.f;
	Age2Weapon.ArcDegrees = 150.f;
	Age2Weapon.MaxTargets = 4;
	Age2Weapon.BuildingDamageMultiplier = 0.3f;
	Age2Weapon.WeaponMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Weapons/SM_SteelAxe.SM_SteelAxe")));
	Age2Weapon.ShieldMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Weapons/SM_KiteShield.SM_KiteShield")));
	// Age 3's two-handed warhammer is modeled (/Game/Art/Weapons/SM_Warhammer) but has no stats yet.
}

const FWarlordWeaponStats& UWarlordCombatSettings::GetWeaponForAge(EFactionAge Age) const
{
	return Age == EFactionAge::Age1 ? Age1Weapon : Age2Weapon;
}
