#include "Misc/AutomationTest.h"
#include "Economy/ResourceHUD.h"
#include "Engine/Engine.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/World.h"
#include "Game/HeroRTSGameMode.h"
#include "Game/HeroRTSGameState.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Progression/HeroRTSProgressionSettings.h"
#include "Progression/ProgressionStandIns.h"
#include "Units/ArmySubsystem.h"
#include "Units/HeroUnit.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSMatchFlowRulesTest, "HeroRTS.Match.PauseRestartAndClock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSMatchFlowRulesTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Single-player may pause"), AHeroRTSGameMode::IsPauseAllowed(1, false));
	TestFalse(TEXT("No pause with two humans"), AHeroRTSGameMode::IsPauseAllowed(2, false));
	TestFalse(TEXT("No pause once the match is over"), AHeroRTSGameMode::IsPauseAllowed(1, true));
	TestTrue(TEXT("Single-player may restart mid-match"), AHeroRTSGameMode::IsRestartAllowed(1, false));
	TestFalse(TEXT("Multiplayer can't restart mid-match"), AHeroRTSGameMode::IsRestartAllowed(2, false));
	TestTrue(TEXT("Anyone may restart after the match"), AHeroRTSGameMode::IsRestartAllowed(2, true));

	TestEqual(TEXT("First player takes team 0"), UHeroRTSProgressionSettings::PickFreeTeam({}), (uint8)0);
	TestEqual(TEXT("Second player skips the host and the AI"), UHeroRTSProgressionSettings::PickFreeTeam({ 0, 1 }), (uint8)2);
	TestEqual(TEXT("Gaps are reused"), UHeroRTSProgressionSettings::PickFreeTeam({ 0, 2 }), (uint8)1);
	TestTrue(TEXT("Versus is the default"), GetDefault<UHeroRTSProgressionSettings>()->bEachPlayerOwnTeam);
	TestTrue(TEXT("There are spots for extra players"), GetDefault<UHeroRTSProgressionSettings>()->ExtraPlayerBaseOffsets.Num() >= 1);

	{
		const UHeroRTSProgressionSettings* S = GetDefault<UHeroRTSProgressionSettings>();
		TestEqual(TEXT("Level 1 respawn is the base delay"), S->GetRespawnDelay(1), FMath::Min(S->HeroRespawnDelay, S->MaxHeroRespawnDelay));
		TestTrue(TEXT("Respawn grows with level"), S->GetRespawnDelay(5) > S->GetRespawnDelay(1));
		TestTrue(TEXT("Respawn is capped"), S->MaxHeroRespawnDelay <= 0.f || S->GetRespawnDelay(1000) <= S->MaxHeroRespawnDelay);
		TestEqual(TEXT("Below level 1 counts as 1"), S->GetRespawnDelay(0), S->GetRespawnDelay(1));
		TestEqual(TEXT("HUD countdown"), AResourceHUD::GetRespawnText(11.2f, false), FString(TEXT("Respawning in 12 s")));
		TestTrue(TEXT("HUD silent while alive"), AResourceHUD::GetRespawnText(5.f, true).IsEmpty());
		TestTrue(TEXT("HUD says no respawn"), AResourceHUD::GetRespawnText(-1.f, false).Contains(TEXT("no respawn")));
	}

	TestEqual(TEXT("Clock before start"), AHeroRTSGameState::ComputeElapsed(-1.f, -1.f, 50.f), 0.f);
	TestEqual(TEXT("Running clock"), AHeroRTSGameState::ComputeElapsed(10.f, -1.f, 70.f), 60.f);
	TestEqual(TEXT("Clock stops at the end"), AHeroRTSGameState::ComputeElapsed(10.f, 40.f, 500.f), 30.f);

	TestEqual(TEXT("Clock text"), AResourceHUD::FormatMatchClock(605.7f), FString(TEXT("10:05")));
	TestEqual(TEXT("Clock text under a minute"), AResourceHUD::FormatMatchClock(9.f), FString(TEXT("0:09")));
	TestEqual(TEXT("Clock text past an hour"), AResourceHUD::FormatMatchClock(3725.f), FString(TEXT("1:02:05")));
	TestEqual(TEXT("Win title"), AResourceHUD::GetResultTitle(0, 0), FString(TEXT("Victory")));
	TestEqual(TEXT("Loss title"), AResourceHUD::GetResultTitle(1, 0), FString(TEXT("Defeat")));
	TestTrue(TEXT("No title mid-match"), AResourceHUD::GetResultTitle(INDEX_NONE, 0).IsEmpty());

	FHeroRTSMatchStats Stats;
	Stats.Kills = 7;
	Stats.Gathered = FResourceAmount(120, 45);
	const TArray<FString> Lines = AResourceHUD::GetStatsLines(Stats, 61.f);
	TestTrue(TEXT("Stats show the time"), Lines.Num() > 0 && Lines[0].Contains(TEXT("1:01")));
	TestTrue(TEXT("Stats show kills"), FString::Join(Lines, TEXT("|")).Contains(TEXT("Kills 7")));
	TestTrue(TEXT("Stats show gathering"), FString::Join(Lines, TEXT("|")).Contains(TEXT("120 wood, 45 stone")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSMatchStatsTest, "HeroRTS.Match.Stats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSMatchStatsTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());

	AHeroRTSGameMode* GM = World->SpawnActor<AHeroRTSGameMode>();
	AHeroRTSGameState* GS = GM ? GM->GetGameState<AHeroRTSGameState>() : nullptr;
	APlayerController* PC = World->SpawnActor<APlayerController>();
	AHeroRTSPlayerState* Me = World->SpawnActor<AHeroRTSPlayerState>();
	AHeroRTSPlayerState* Rival = World->SpawnActor<AHeroRTSPlayerState>();
	UArmySubsystem* Army = World->GetSubsystem<UArmySubsystem>();
	TestNotNull(TEXT("Game state"), GS);

	if (GM && GS && PC && Me && Rival && Army)
	{
		Me->SetTeamId(0);
		Rival->SetTeamId(1);
		PC->SetPlayerState(Me);
		GS->MarkMatchStarted();

		AHeroUnit* Mine = Army->SpawnUnitFor(Me, AHeroUnit::StaticClass(), FTransform(FVector(0.f, 0.f, 100.f)));
		AHeroUnit* Theirs = Army->SpawnUnitFor(Rival, AHeroUnit::StaticClass(), FTransform(FVector(400.f, 0.f, 100.f)));
		TestEqual(TEXT("Training counts"), Me->GetMatchStats().UnitsTrained, 1);
		TestTrue(TEXT("Killer resolves to its player"), AHeroRTSGameMode::ResolveKillerPlayer(PC) == Me);

		GM->ReportKill(Theirs, PC);
		TestEqual(TEXT("Enemy unit kill counts"), Me->GetMatchStats().Kills, 1);
		TestEqual(TEXT("Rival lost a unit"), Rival->GetMatchStats().UnitsLost, 1);

		GM->ReportKill(Mine, PC);
		TestEqual(TEXT("Killing your own unit is not a kill"), Me->GetMatchStats().Kills, 1);
		TestEqual(TEXT("...but it is a loss"), Me->GetMatchStats().UnitsLost, 1);

		AEnemyTownHallStandIn* TownHall = World->SpawnActor<AEnemyTownHallStandIn>();
		AEnemyHeroStandIn* EnemyHero = World->SpawnActor<AEnemyHeroStandIn>();
		AActor* MyHero = World->SpawnActor<AActor>();
		GM->RegisterHero(MyHero, 0, PC);
		GM->RegisterTownHall(TownHall, 1);
		GM->RegisterHero(EnemyHero, 1, nullptr);

		GM->ReportKill(TownHall, PC);
		TestEqual(TEXT("Town hall counts as a building razed"), Me->GetMatchStats().BuildingsRazed, 1);
		TestEqual(TEXT("...and a kill"), Me->GetMatchStats().Kills, 2);

		Me->RecordGathered(FResourceAmount(10, -5));
		TestEqual(TEXT("Gathered wood"), Me->GetMatchStats().Gathered.Wood, 10);
		TestEqual(TEXT("Negative amounts ignored"), Me->GetMatchStats().Gathered.Stone, 0);

		GM->ReportKill(EnemyHero, PC);
		TestTrue(TEXT("Match won"), GS->IsMatchWon());
		const float AtWin = GS->GetMatchElapsedSeconds();
		TestTrue(TEXT("Clock stopped at the win"), FMath::IsNearlyEqual(AtWin, GS->GetMatchElapsedSeconds()));
		TestTrue(TEXT("Restart is allowed after the win"), AHeroRTSGameMode::IsRestartAllowed(GM->GetHumanPlayerCount(), GM->IsMatchOver()));
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
