#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/DamageEvents.h"
#include "Game/HeroRTSGameMode.h"
#include "Game/HeroRTSGameState.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Progression/ProgressionStandIns.h"
#include "Progression/HeroProgressionComponent.h"
#include "Progression/HeroRTSMatchOutcome.h"
#include "Progression/HeroRTSProgressionSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSLevelForXPTest, "HeroRTS.Progression.LevelForXP",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSLevelForXPTest::RunTest(const FString& Parameters)
{
	const TArray<int32> Thresholds = { 100, 250, 450 };
	TestEqual(TEXT("No XP is level 1"), UHeroRTSProgressionSettings::LevelForXP(0, Thresholds), 1);
	TestEqual(TEXT("Just short stays level 1"), UHeroRTSProgressionSettings::LevelForXP(99, Thresholds), 1);
	TestEqual(TEXT("Exactly the threshold levels up"), UHeroRTSProgressionSettings::LevelForXP(100, Thresholds), 2);
	TestEqual(TEXT("Mid range"), UHeroRTSProgressionSettings::LevelForXP(300, Thresholds), 3);
	TestEqual(TEXT("Capped at entries + 1"), UHeroRTSProgressionSettings::LevelForXP(100000, Thresholds), 4);
	TestEqual(TEXT("No thresholds is always level 1"), UHeroRTSProgressionSettings::LevelForXP(500, TArray<int32>()), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSMatchOutcomeTest, "HeroRTS.Progression.WinCondition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSMatchOutcomeTest::RunTest(const FString& Parameters)
{
	// Raze the enemy town hall, then kill the enemy hero.
	{
		FHeroRTSMatchOutcome Match;
		Match.TownHallBuilt(0);
		Match.TownHallBuilt(1);
		TestEqual(TEXT("No winner at start"), Match.GetWinningTeam(), (int32)INDEX_NONE);

		TestTrue(TEXT("Hero respawns while its town hall stands"), Match.HeroDied(1));
		Match.HeroRespawned(1);
		TestEqual(TEXT("Killing the hero alone does not win"), Match.GetWinningTeam(), (int32)INDEX_NONE);

		TestTrue(TEXT("Last town hall reported as razed"), Match.TownHallDestroyed(1));
		TestFalse(TEXT("Razing alone does not eliminate a living hero"), Match.IsEliminated(1));
		TestEqual(TEXT("Razing alone does not win"), Match.GetWinningTeam(), (int32)INDEX_NONE);

		TestFalse(TEXT("No respawn after the town hall falls"), Match.HeroDied(1));
		TestTrue(TEXT("Team 1 is out"), Match.IsEliminated(1));
		TestEqual(TEXT("Team 0 wins"), Match.GetWinningTeam(), 0);

		Match.HeroRespawned(1);
		TestTrue(TEXT("An eliminated hero stays dead"), Match.IsEliminated(1));
	}

	// Two town halls: both must fall.
	{
		FHeroRTSMatchOutcome Match;
		Match.AddTeam(0);
		Match.TownHallBuilt(1);
		Match.TownHallBuilt(1);
		TestFalse(TEXT("One of two razed is not the last"), Match.TownHallDestroyed(1));
		TestTrue(TEXT("Still respawns"), Match.CanRespawn(1));
		TestTrue(TEXT("Second one is the last"), Match.TownHallDestroyed(1));
		TestFalse(TEXT("Extra destroy report changes nothing"), Match.TownHallDestroyed(1));
	}

	// The hero is dead when the town hall falls: no respawn left, the team is out.
	{
		FHeroRTSMatchOutcome Match;
		Match.AddTeam(0);
		Match.TownHallBuilt(1);
		Match.HeroDied(1);
		Match.TownHallDestroyed(1);
		TestFalse(TEXT("Pending respawn is cancelled"), Match.CanRespawn(1));
		TestEqual(TEXT("Team 0 wins"), Match.GetWinningTeam(), 0);
	}

	// A team that has not built a town hall yet still respawns.
	{
		FHeroRTSMatchOutcome Match;
		Match.AddTeam(0);
		Match.TownHallBuilt(1);
		TestTrue(TEXT("Respawns before the first town hall"), Match.HeroDied(0));
		TestFalse(TEXT("Not out"), Match.IsEliminated(0));
	}

	// A single team never wins by default.
	{
		FHeroRTSMatchOutcome Match;
		Match.AddTeam(0);
		TestEqual(TEXT("One team alone has no winner"), Match.GetWinningTeam(), (int32)INDEX_NONE);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSXPAndAgeTest, "HeroRTS.Progression.XPAndAge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSXPAndAgeTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	AHeroRTSPlayerState* PS = World->SpawnActor<AHeroRTSPlayerState>();
	UHeroProgressionComponent* Progression = UHeroProgressionComponent::FindOrAdd(PS);
	TestNotNull(TEXT("Progression added"), Progression);
	TestTrue(TEXT("FindOrAdd returns the same component"), UHeroProgressionComponent::FindOrAdd(PS) == Progression);

	if (PS && Progression && Settings->TotalXPForLevel.Num() >= 2)
	{
		int32 LevelBroadcasts = 0;
		PS->OnHeroLevelChanged.AddLambda([&LevelBroadcasts](AHeroRTSPlayerState*) { ++LevelBroadcasts; });

		Progression->AddXP(Settings->TotalXPForLevel[0] - 1);
		TestEqual(TEXT("Still level 1"), PS->GetHeroLevel(), 1);
		TestEqual(TEXT("Next level needs the first threshold"), Progression->GetXPForNextLevel(), Settings->TotalXPForLevel[0]);
		Progression->AddXP(Settings->TotalXPForLevel[1]);
		TestEqual(TEXT("Jumped to level 3"), PS->GetHeroLevel(), 3);
		TestEqual(TEXT("One level change broadcast"), LevelBroadcasts, 1);
		Progression->AddXP(-50);
		TestEqual(TEXT("Negative XP ignored"), Progression->GetXP(), Settings->TotalXPForLevel[0] - 1 + Settings->TotalXPForLevel[1]);

		const FResourceAmount Cost = Settings->Age2Cost;
		TestFalse(TEXT("Cannot buy Age 2 while broke"), Progression->TryAdvanceAge());
		TestEqual(TEXT("Still Age 1"), PS->GetFactionAge(), EFactionAge::Age1);

		PS->AddResources(FResourceAmount(Cost.Wood + 5, Cost.Stone));
		TestTrue(TEXT("Age 2 bought"), Progression->TryAdvanceAge());
		TestEqual(TEXT("Now Age 2"), PS->GetFactionAge(), EFactionAge::Age2);
		TestEqual(TEXT("Wood spent"), PS->GetResources().Wood, 5);
		TestEqual(TEXT("Stone spent"), PS->GetResources().Stone, 0);

		const FResourceAmount Cost3 = Settings->Age3Cost;
		TestTrue(TEXT("Next price is Age 3's"), Progression->GetNextAgeCost().Wood == Cost3.Wood && Progression->GetNextAgeCost().Stone == Cost3.Stone);
		PS->AddResources(Cost3);
		TestTrue(TEXT("Age 3 bought"), Progression->TryAdvanceAge());
		TestEqual(TEXT("Now Age 3"), PS->GetFactionAge(), EFactionAge::Age3);
		PS->AddResources(FResourceAmount(100000, 100000));
		TestFalse(TEXT("No age past Age 3"), Progression->TryAdvanceAge());
		TestEqual(TEXT("Stays Age 3"), PS->GetFactionAge(), EFactionAge::Age3);
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSKillAndWinTest, "HeroRTS.Progression.KillXPAndWin",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSKillAndWinTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	// Initialised actors get PreInitializeComponents, which is where the game mode spawns its game state.
	World->InitializeActorsForPlay(FURL());

	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	AHeroRTSGameMode* GM = World->SpawnActor<AHeroRTSGameMode>();
	AHeroRTSGameState* GS = GM ? GM->GetGameState<AHeroRTSGameState>() : nullptr;
	APlayerController* PC = World->SpawnActor<APlayerController>();
	AHeroRTSPlayerState* PS = World->SpawnActor<AHeroRTSPlayerState>();
	AActor* PlayerHero = World->SpawnActor<AActor>();
	AEnemyTownHallStandIn* TownHall = World->SpawnActor<AEnemyTownHallStandIn>();
	AEnemyHeroStandIn* EnemyHero = World->SpawnActor<AEnemyHeroStandIn>();
	TestNotNull(TEXT("Game state"), GS);

	if (GM && GS && PC && PS && PlayerHero && TownHall && EnemyHero)
	{
		PC->SetPlayerState(PS);
		UHeroProgressionComponent* Progression = UHeroProgressionComponent::FindOrAdd(PS);
		// The world never begins play here, so register by hand what BeginPlay and spawning would.
		GM->RegisterHero(PlayerHero, 0, nullptr);
		GM->RegisterTownHall(TownHall, 1);
		GM->RegisterHero(EnemyHero, 1, nullptr);

		GM->ReportKill(EnemyHero, PC);
		TestEqual(TEXT("Hero kill XP"), Progression->GetXP(), Settings->XPForHero);
		TestTrue(TEXT("Enemy hero respawns while its town hall stands"), GM->CanTeamRespawnHero(1));
		TestFalse(TEXT("No winner yet"), GS->IsMatchWon());
		GM->RegisterHero(EnemyHero, 1, nullptr); // what Revive does

		GM->ReportKill(TownHall, PC);
		TestFalse(TEXT("Razed: no more respawn"), GM->CanTeamRespawnHero(1));
		TestFalse(TEXT("Razing alone does not win"), GS->IsMatchWon());

		const int32 XPBefore = Progression->GetXP();
		GM->ReportKill(EnemyHero, PC);
		TestEqual(TEXT("Final hero kill XP"), Progression->GetXP(), XPBefore + Settings->XPForHero);
		TestTrue(TEXT("Match won"), GS->IsMatchWon());
		TestEqual(TEXT("The player's team wins"), GS->GetWinningTeam(), 0);
		TestTrue(TEXT("Game mode knows the match is over"), GM->IsMatchOver());
	}

	// A dummy takes damage through TakeDamage and dies at zero.
	if (ATargetDummy* Dummy = World->SpawnActor<ATargetDummy>())
	{
		Dummy->DispatchBeginPlay();
		TestEqual(TEXT("Dummy starts at full health"), Dummy->GetHealth(), Settings->TargetDummyHealth);
		Dummy->TakeDamage(Settings->TargetDummyHealth - 1.f, FDamageEvent(), nullptr, nullptr);
		TestFalse(TEXT("Still standing"), Dummy->IsDead());
		Dummy->TakeDamage(5.f, FDamageEvent(), nullptr, nullptr);
		TestTrue(TEXT("Dead at zero"), Dummy->IsDead());
		TestTrue(TEXT("Hidden when dead"), Dummy->IsHidden());
		Dummy->Revive();
		TestFalse(TEXT("Revived"), Dummy->IsDead());
		TestEqual(TEXT("Back to full health"), Dummy->GetHealth(), Settings->TargetDummyHealth);
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
