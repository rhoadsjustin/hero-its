#include "Misc/AutomationTest.h"
#include "Abilities/WarlordAbilities.h"
#include "Abilities/WarlordCombatLibrary.h"
#include "Abilities/WarlordCombatSettings.h"
#include "AbilitySystemComponent.h"
#include "Economy/ResourceHUD.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/HeroRTSPlayerState.h"
#include "Hero/HeroCharacter.h"
#include "Progression/HeroRTSProgressionSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSAge3WarhammerTest, "HeroRTS.Warlord.Age3Warhammer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSAge3WarhammerTest::RunTest(const FString& Parameters)
{
	const UWarlordCombatSettings& Combat = UWarlordCombatSettings::Get();
	const FWarlordWeaponStats& Axe = Combat.GetWeaponForAge(EFactionAge::Age2);
	const FWarlordWeaponStats& Hammer = Combat.GetWeaponForAge(EFactionAge::Age3);
	TestTrue(TEXT("Age 3 has its own weapon"), &Hammer == &Combat.Age3Weapon);
	TestTrue(TEXT("Hammer breaks buildings better than the axe"), Hammer.BuildingDamageMultiplier > Axe.BuildingDamageMultiplier);
	TestTrue(TEXT("Hammer hits do full damage or more to buildings"), Hammer.BuildingDamageMultiplier >= 1.f);
	TestTrue(TEXT("Hammer swings are slower"), Hammer.SwingInterval > Axe.SwingInterval);
	TestTrue(TEXT("Hammer hits harder"), Hammer.ComboDamage.Num() > 0 && Axe.ComboDamage.Num() > 0 && Hammer.ComboDamage[0] > Axe.ComboDamage[0]);

	const UHeroRTSProgressionSettings* Progression = GetDefault<UHeroRTSProgressionSettings>();
	TestTrue(TEXT("Age 3 can be bought"), Progression->MaxFactionAge == EFactionAge::Age3);
	TestTrue(TEXT("Age 3 costs more than Age 2"),
		Progression->Age3Cost.Wood + Progression->Age3Cost.Stone > Progression->Age2Cost.Wood + Progression->Age2Cost.Stone);
	TestTrue(TEXT("Nothing past Age 3"), Progression->GetCostToAdvanceFrom(EFactionAge::Age3).Wood == 0);

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	AHeroRTSPlayerState* PS = World->SpawnActor<AHeroRTSPlayerState>();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AHeroCharacter* Hero = World->SpawnActor<AHeroCharacter>(FVector(0, 0, 100), FRotator::ZeroRotator, Params);
	if (TestNotNull(TEXT("Hero spawned"), Hero) && PS)
	{
		Hero->InitCombat();
		Hero->SetPlayerState(PS);
		Hero->BindToPlayerState(PS);
		TestTrue(TEXT("Sword and shield in Age 1"), Hero->HasShieldEquipped());

		PS->SetFactionAge(EFactionAge::Age3);
		TestTrue(TEXT("Age 3 swaps to the hammer"), Hero->GetWeaponAge() == EFactionAge::Age3);
		TestEqual(TEXT("Hammer stats in use"), Hero->GetCurrentWeaponStats().BuildingDamageMultiplier, Hammer.BuildingDamageMultiplier);
		TestFalse(TEXT("No shield with a two-handed hammer"), Hero->HasShieldEquipped());
		TestEqual(TEXT("Building damage scale follows the hammer"),
			UWarlordCombatLibrary::GetBuildingDamageMultiplier(Hero), Hammer.BuildingDamageMultiplier);
		TestTrue(TEXT("War Cry kept in Age 3"),
			Hero->GetAbilitySystemComponent()->FindAbilitySpecFromClass(UWarlordAbility_WarCry::StaticClass()) != nullptr);
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
