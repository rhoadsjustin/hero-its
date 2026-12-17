#include "Misc/AutomationTest.h"
#include "Buildings/BuildingPlacementRules.h"
#include "Buildings/HeroTower.h"
#include "Buildings/HeroTownHall.h"
#include "Economy/HeroWorker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/HeroRTSGameState.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Progression/HeroRTSMatchOutcome.h"
#include "Units/ArmyCommandComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace HeroRepairTest
{
	struct FTestWorld
	{
		UWorld* World = nullptr;

		FTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
		}

		~FTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		AHeroRTSPlayerState* MakePlayer(uint8 Team, const FResourceAmount& Start)
		{
			AHeroRTSPlayerState* PS = World->SpawnActor<AHeroRTSPlayerState>();
			PS->SetTeamId(Team);
			PS->AddResources(Start);
			return PS;
		}

		template <typename T>
		T* SpawnBuilding(uint8 Team, const FVector& Location, AHeroRTSPlayerState* Owner)
		{
			const FTransform Transform(Location);
			T* Building = World->SpawnActorDeferred<T>(T::StaticClass(), Transform, nullptr, nullptr,
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			Building->SetOwningPlayer(Owner);
			Building->SetTeamId(Team);
			Building->FinishSpawning(Transform);
			return Building;
		}

		AHeroWorker* SpawnWorker(AHeroRTSPlayerState* Owner, const FVector& Location)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AHeroWorker* Worker = World->SpawnActor<AHeroWorker>(AHeroWorker::StaticClass(), FTransform(Location), Params);
			Worker->SetOwningPlayer(Owner);
			return Worker;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSRepairTest, "HeroRTS.Buildings.Repair",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSRepairTest::RunTest(const FString& Parameters)
{
	// Cost: half the build cost for a full repair, pro rata, fractions carried over.
	FVector2D Carry = FVector2D::ZeroVector;
	FResourceAmount Due = AHeroWorker::ComputeRepairCost(FResourceAmount(400, 300), 2000.f, 1000.f, 0.5f, Carry);
	TestEqual(TEXT("Half the hall's health: a quarter of its wood"), Due.Wood, 100);
	TestEqual(TEXT("...and of its stone"), Due.Stone, 75);
	Carry = FVector2D::ZeroVector;
	int32 Wood = 0;
	for (int32 i = 0; i < 100; ++i)
	{
		Wood += AHeroWorker::ComputeRepairCost(FResourceAmount(400, 300), 2000.f, 10.f, 0.5f, Carry).Wood;
	}
	TestEqual(TEXT("Small steps add up to the same price"), Wood, 100);

	HeroRepairTest::FTestWorld W;
	AHeroRTSPlayerState* Me = W.MakePlayer(0, FResourceAmount(1000, 1000));
	AHeroRTSPlayerState* Rival = W.MakePlayer(2, FResourceAmount(1000, 1000));
	AHeroTower* Tower = W.SpawnBuilding<AHeroTower>(0, FVector(0, 0, 400), Me);
	AHeroTower* EnemyTower = W.SpawnBuilding<AHeroTower>(2, FVector(-3000, 0, 400), Rival);
	AHeroWorker* Worker = W.SpawnWorker(Me, Tower->GetActorLocation());
	AHeroWorker* TheirWorker = W.SpawnWorker(Rival, Tower->GetActorLocation());
	if (!TestNotNull(TEXT("Spawned"), Worker) || !TheirWorker || !Tower || !EnemyTower)
	{
		return false;
	}

	TestFalse(TEXT("Nothing to repair at full health"), Worker->OrderRepair(Tower));
	UGameplayStatics::ApplyDamage(Tower, 200.f, nullptr, EnemyTower, UDamageType::StaticClass());
	const float Damaged = Tower->GetHealth();
	TestTrue(TEXT("Tower damaged"), Tower->NeedsRepair());
	TestFalse(TEXT("An enemy worker can't repair it"), TheirWorker->OrderRepair(Tower));

	// Right click with a worker selected on the damaged building: repair.
	const int32 Taken = UArmyCommandComponent::ExecuteWorkerOrder(Me, { Worker }, Tower->GetActorLocation(), Tower, 160.f);
	TestEqual(TEXT("Right click on own damaged building repairs"), Taken, 1);
	TestTrue(TEXT("Worker repairing"), Worker->GetWorkerState() == EWorkerState::Repairing);

	const FResourceAmount Before = Me->GetResources();
	Worker->StepGather(1.f);
	TestTrue(TEXT("One second of repair adds health"), Tower->GetHealth() > Damaged);
	for (int32 i = 0; i < 60 && Tower->NeedsRepair(); ++i)
	{
		Worker->StepGather(1.f);
	}
	TestEqual(TEXT("Repaired to full"), Tower->GetHealth(), Tower->GetMaxHealth());
	const int32 Spent = (Before.Wood - Me->GetResources().Wood) + (Before.Stone - Me->GetResources().Stone);
	TestTrue(TEXT("Repair cost something"), Spent > 0);
	Worker->StepGather(0.1f);
	TestTrue(TEXT("Worker stops repairing a whole building"), Worker->GetWorkerState() != EWorkerState::Repairing);

	// A destroyed building is gone for good.
	UGameplayStatics::ApplyDamage(Tower, Tower->GetMaxHealth() * 2.f, nullptr, EnemyTower, UDamageType::StaticClass());
	TestTrue(TEXT("Destroyed"), Tower->IsDestroyed());
	TestEqual(TEXT("A destroyed building can't be repaired"), Tower->Repair(100.f), 0.f);
	TestFalse(TEXT("...or ordered repaired"), Worker->OrderRepair(Tower));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSTownHallNoRebuildTest, "HeroRTS.Buildings.TownHallNoRebuild",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSTownHallNoRebuildTest::RunTest(const FString& Parameters)
{
	HeroRepairTest::FTestWorld W;
	AHeroRTSGameState* GS = W.World->SpawnActor<AHeroRTSGameState>();
	W.World->SetGameState(GS);
	AHeroRTSPlayerState* Me = W.MakePlayer(0, FResourceAmount(5000, 5000));
	if (!TestNotNull(TEXT("Game state"), GS) || !Me)
	{
		return false;
	}

	FHeroRTSMatchOutcome Outcome;
	Outcome.AddTeam(0);
	Outcome.AddTeam(1);
	GS->SetMatchOutcome(Outcome.GetTeams(), INDEX_NONE);
	TestFalse(TEXT("No town hall yet is not 'lost'"), GS->IsTownHallLost(0));
	TestTrue(TEXT("First town hall is allowed"),
		HeroBuildingPlacement::CanPlace(W.World, Me, AHeroTownHall::StaticClass(), FVector::ZeroVector, 0.f, nullptr)
			!= EBuildingPlaceResult::TownHallLost);

	Outcome.TownHallBuilt(0);
	Outcome.TownHallDestroyed(0);
	GS->SetMatchOutcome(Outcome.GetTeams(), INDEX_NONE);
	TestTrue(TEXT("Razed town hall is lost"), GS->IsTownHallLost(0));
	TestEqual(TEXT("A razed town hall can't be rebuilt"),
		HeroBuildingPlacement::CanPlace(W.World, Me, AHeroTownHall::StaticClass(), FVector::ZeroVector, 0.f, nullptr),
		EBuildingPlaceResult::TownHallLost);
	TestFalse(TEXT("Other teams are unaffected"), GS->IsTownHallLost(1));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
