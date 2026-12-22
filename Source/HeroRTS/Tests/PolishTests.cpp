#include "Misc/AutomationTest.h"
#include "Abilities/WarlordCombatSettings.h"
#include "Economy/ResourceHUD.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Feedback/HeroFeedbackSubsystem.h"
#include "Feedback/HeroVitals.h"
#include "Game/HeroRTSGameMode.h"
#include "Hero/HeroCharacter.h"
#include "Progression/ProgressionStandIns.h"
#include "Sound/SoundBase.h"
#include "UI/HeroCanvas.h"
#include "UI/HeroMenuComponent.h"
#include "Units/HeroUnit.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSMenuTest, "HeroRTS.UI.Menu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSMenuTest::RunTest(const FString& Parameters)
{
	using EScreen = EHeroMenuScreen;
	using EItem = EHeroMenuItem;
	auto Build = [](EScreen Screen, bool bRestart, bool bQuit) { return UHeroMenuComponent::BuildItems(Screen, bRestart, bQuit); };

	// The first item is what A or Enter does straight away, so it must never throw the match away.
	TestTrue(TEXT("Pause opens on Resume"), Build(EScreen::Pause, true, true)[0] == EItem::Resume);
	TestTrue(TEXT("Start opens on Start match"), Build(EScreen::Start, true, true)[0] == EItem::StartMatch);
	TestTrue(TEXT("Result opens on Play again"), Build(EScreen::Result, true, true)[0] == EItem::PlayAgain);
	TestTrue(TEXT("Pause offers a restart in single-player"), Build(EScreen::Pause, true, false).Contains(EItem::Restart));
	TestFalse(TEXT("...and not when restarting isn't allowed"), Build(EScreen::Pause, false, false).Contains(EItem::Restart));
	TestFalse(TEXT("No quit item on consoles"), Build(EScreen::Start, true, false).Contains(EItem::Quit));
	TestEqual(TEXT("Nothing to pick with no menu"), Build(EScreen::None, true, true).Num(), 0);

	TestEqual(TEXT("Up from the top wraps"), UHeroMenuComponent::Step(0, -1, 3), 2);
	TestEqual(TEXT("Down from the bottom wraps"), UHeroMenuComponent::Step(2, 1, 3), 0);
	TestEqual(TEXT("Empty menu"), UHeroMenuComponent::Step(0, 1, 0), 0);

	TestTrue(TEXT("A match opens on the start screen"), AHeroRTSGameMode::WantsStartScreen(TEXT(""), true, false));
	TestFalse(TEXT("Not after a restart"), AHeroRTSGameMode::WantsStartScreen(TEXT(""), true, true));
	TestFalse(TEXT("Not in multiplayer"), AHeroRTSGameMode::WantsStartScreen(TEXT(""), false, false));
	TestFalse(TEXT("Not for the playtest bot"), AHeroRTSGameMode::WantsStartScreen(TEXT("-HeroPlaytest"), true, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSObjectiveTest, "HeroRTS.UI.Objective",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSObjectiveTest::RunTest(const FString& Parameters)
{
	FHeroObjectiveInput In;
	auto Says = [&In](const TCHAR* Part, bool bGamepad = false) { return AResourceHUD::GetObjectiveText(In, bGamepad).Contains(Part); };
	TestTrue(TEXT("Opens by sending the player to command view"), Says(TEXT("Tab")) && Says(TEXT("town hall")));
	TestTrue(TEXT("Names the pad button on a pad"), Says(TEXT("Press View"), true));
	In.bCommandView = true;
	TestTrue(TEXT("Then the town hall"), Says(TEXT("Place your town hall")));
	In.bHasTownHall = true;
	TestTrue(TEXT("Then the barracks"), Says(TEXT("barracks")));
	In.bHasBarracks = true;
	TestTrue(TEXT("Then soldiers"), Says(TEXT("Train soldiers")));
	In.ArmySize = 3;
	TestTrue(TEXT("Then the enemy base"), Says(TEXT("raze the enemy town hall")));
	In.bCanAffordAge = true;
	TestTrue(TEXT("An affordable age comes first"), Says(TEXT("next age")));
	In.bEnemyTownHallStanding = false;
	TestTrue(TEXT("Last, the hero"), Says(TEXT("Kill the enemy hero")));
	In.bTownHallLost = true;
	TestTrue(TEXT("Losing the hall outranks all"), Says(TEXT("won't come back")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSVitalsTest, "HeroRTS.Feedback.Vitals",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSVitalsTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());

	AHeroUnit* Unit = World->SpawnActor<AHeroUnit>();
	ATargetDummy* Dummy = World->SpawnActor<ATargetDummy>(FVector(500.f, 0.f, 0.f), FRotator::ZeroRotator);
	AActor* Prop = World->SpawnActor<AActor>();
	FHeroVitals Vitals;
	TestTrue(TEXT("Units fight"), FHeroVitals::Read(Unit, Vitals));
	TestEqual(TEXT("A fresh unit is at full health"), Vitals.GetFraction(), 1.f);
	TestTrue(TEXT("Dummies fight"), FHeroVitals::Read(Dummy, Vitals) && Vitals.bDummy);
	TestFalse(TEXT("Props don't"), FHeroVitals::Read(Prop, Vitals));
	TestFalse(TEXT("Nor does nothing"), FHeroVitals::Read(nullptr, Vitals));
	int32 Found = 0;
	FHeroVitals::ForEach(World, [&Found](AActor*, const FHeroVitals&) { ++Found; });
	TestEqual(TEXT("Each fighter is visited once"), Found, 2);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSSoundsTest, "HeroRTS.Feedback.SoundsExist",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSSoundsTest::RunTest(const FString& Parameters)
{
	for (int32 Index = 0; Index < static_cast<int32>(EHeroSound::Count); ++Index)
	{
		const FString Name = UHeroFeedbackSubsystem::GetSoundName(static_cast<EHeroSound>(Index));
		TestNotNull(*Name, LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/%s.%s"), *Name, *Name)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSHealthRegenTest, "HeroRTS.Warlord.HealthRegen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSHealthRegenTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());

	const UWarlordCombatSettings& Settings = UWarlordCombatSettings::Get();
	AHeroCharacter* Hero = World->SpawnActor<AHeroCharacter>();
	Hero->InitCombat();
	Hero->TakeDamage(500.f, FDamageEvent(), nullptr, nullptr);
	const float Hurt = Hero->GetHealth();
	TestTrue(TEXT("The hit landed"), Hurt < Hero->GetMaxHealth());
	Hero->TickHealthRegen(Settings.HealthRegenDelay * 0.5f);
	TestEqual(TEXT("No healing right after a hit"), Hero->GetHealth(), Hurt);
	Hero->TickHealthRegen(Settings.HealthRegenDelay * 0.4f);
	Hero->TakeDamage(10.f, FDamageEvent(), nullptr, nullptr);
	const float HurtAgain = Hero->GetHealth();
	Hero->TickHealthRegen(Settings.HealthRegenDelay * 0.5f);
	TestEqual(TEXT("Another hit starts the wait over"), Hero->GetHealth(), HurtAgain);
	Hero->TickHealthRegen(Settings.HealthRegenDelay * 0.5f);
	TestTrue(TEXT("Then he heals"), Hero->GetHealth() > HurtAgain);
	Hero->TickHealthRegen(10000.f);
	TestEqual(TEXT("Never past full"), Hero->GetHealth(), Hero->GetMaxHealth());

	Hero->TakeDamage(100000.f, FDamageEvent(), nullptr, nullptr);
	Hero->TickHealthRegen(10000.f);
	TestTrue(TEXT("The dead stay dead"), Hero->IsDead() && Hero->GetHealth() <= 0.f);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
