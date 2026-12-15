#include "Misc/AutomationTest.h"
#include "Game/HeroRTSPlayerState.h"
#include "Engine/World.h"
#include "Tests/AutomationCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSResourceAmountTest, "HeroRTS.Types.ResourceAmount",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSResourceAmountTest::RunTest(const FString& Parameters)
{
	const FResourceAmount Bank(100, 50);
	TestTrue(TEXT("Exact cost is affordable"), FResourceAmount(100, 50).CoveredBy(Bank));
	TestFalse(TEXT("Too much stone is not affordable"), FResourceAmount(10, 51).CoveredBy(Bank));
	TestEqual(TEXT("Get wood"), Bank.Get(EHeroResource::Wood), 100);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSPlayerStateSpendTest, "HeroRTS.PlayerState.Spend",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSPlayerStateSpendTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	AHeroRTSPlayerState* PS = World->SpawnActor<AHeroRTSPlayerState>();
	TestNotNull(TEXT("Player state spawned"), PS);
	if (PS)
	{
		int32 Broadcasts = 0;
		PS->OnResourcesChanged.AddLambda([&Broadcasts](AHeroRTSPlayerState*) { ++Broadcasts; });

		PS->AddResources(FResourceAmount(100, 40));
		TestFalse(TEXT("Cannot overspend"), PS->TrySpend(FResourceAmount(50, 50)));
		TestEqual(TEXT("Failed spend changes nothing"), PS->GetResources().Stone, 40);
		TestTrue(TEXT("Affordable spend succeeds"), PS->TrySpend(FResourceAmount(60, 40)));
		TestEqual(TEXT("Wood left"), PS->GetResources().Wood, 40);
		TestEqual(TEXT("Stone left"), PS->GetResources().Stone, 0);
		TestEqual(TEXT("Delegate fired for add and spend"), Broadcasts, 2);

		PS->SetHeroLevel(0);
		TestEqual(TEXT("Hero level floors at 1"), PS->GetHeroLevel(), 1);
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
