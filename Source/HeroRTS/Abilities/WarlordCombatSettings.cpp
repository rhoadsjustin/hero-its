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

	// GUESS: slower than the axe but each blow lands harder; the third blow is a big overhead.
	// 1.5x against buildings versus 0.3x for the sword and axe makes the hammer the siege weapon.
	Age3Weapon.DisplayName = NSLOCTEXT("Warlord", "Age3Weapon", "Two-Handed Warhammer");
	Age3Weapon.ComboDamage = {95.f, 95.f, 160.f};
	Age3Weapon.SwingInterval = 0.9f;
	Age3Weapon.ComboWindow = 1.6f;
	Age3Weapon.Range = 250.f;
	Age3Weapon.ArcDegrees = 120.f;
	Age3Weapon.MaxTargets = 3;
	Age3Weapon.BuildingDamageMultiplier = 1.5f;
	Age3Weapon.WeaponMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Game/Art/Weapons/SM_Warhammer.SM_Warhammer")));
	// No shield: the hammer takes both hands.
}

const FWarlordWeaponStats& UWarlordCombatSettings::GetWeaponForAge(EFactionAge Age) const
{
	switch (Age)
	{
	case EFactionAge::Age1: return Age1Weapon;
	case EFactionAge::Age2: return Age2Weapon;
	default: return Age3Weapon;
	}
}
