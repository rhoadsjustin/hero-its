#include "Misc/AutomationTest.h"
#include "Buildings/HeroTower.h"
#include "Buildings/HeroTownHall.h"
#include "Economy/HeroWorker.h"
#include "Economy/ResourceDropOffComponent.h"
#include "Economy/ResourceHUD.h"
#include "Economy/ResourceNode.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace HeroRTSEconomyTest
{
	/** A throwaway game world for one test; destroyed when it goes out of scope. */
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

		template <typename T>
		T* Spawn(const FVector& Location = FVector::ZeroVector)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<T>(T::StaticClass(), FTransform(Location), Params);
		}

		AResourceNode* SpawnNode(EHeroResource Type, int32 Amount, const FVector& Location)
		{
			AResourceNode* Node = Spawn<AResourceNode>(Location);
			Node->SetResourceType(Type);
			Node->SetRemaining(Amount);
			return Node;
		}

		UResourceDropOffComponent* SpawnDropOff(uint8 TeamId, const FVector& Location)
		{
			AActor* Hall = Spawn<AActor>();
			UResourceDropOffComponent* DropOff = NewObject<UResourceDropOffComponent>(Hall);
			DropOff->SetTeamId(TeamId);
			DropOff->RegisterComponent();
			// A bare actor has no root, so its location is always the origin; tests place drop-offs there.
			check(Location.IsZero());
			return DropOff;
		}
	};

	/** Steps the worker through Idle -> MovingToNode -> Gathering -> Returning -> deliver. */
	void RunOneTrip(AHeroWorker* Worker)
	{
		for (int32 Step = 0; Step < 8; ++Step)
		{
			Worker->StepGather(Worker->GetGatherSeconds());
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSEconomyNodeTest, "HeroRTS.Economy.NodeHarvest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSEconomyNodeTest::RunTest(const FString& Parameters)
{
	HeroRTSEconomyTest::FTestWorld W;
	AResourceNode* Tree = W.SpawnNode(EHeroResource::Wood, 15, FVector(1000.f, 0.f, 0.f));
	AResourceNode* Rock = W.SpawnNode(EHeroResource::Stone, 50, FVector(200.f, 0.f, 0.f));

	TestTrue(TEXT("Nearest wood skips the closer rock"),
		AResourceNode::FindNearest(W.World, FVector::ZeroVector, EHeroResource::Wood, false, 5000.f) == Tree);
	TestTrue(TEXT("Nearest of any type is the rock"),
		AResourceNode::FindNearest(W.World, FVector::ZeroVector, EHeroResource::Wood, true, 5000.f) == Rock);
	TestNull(TEXT("Search radius is respected"),
		AResourceNode::FindNearest(W.World, FVector::ZeroVector, EHeroResource::Wood, false, 500.f));

	TestEqual(TEXT("First harvest takes what was asked"), Tree->Harvest(10), 10);
	TestEqual(TEXT("Second harvest takes only what is left"), Tree->Harvest(10), 5);
	TestFalse(TEXT("Empty node is destroyed"), IsValid(Tree));
	TestEqual(TEXT("Negative requests take nothing"), Rock->Harvest(-5), 0);
	TestEqual(TEXT("Rock untouched"), Rock->GetRemaining(), 50);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSEconomyGatherLoopTest, "HeroRTS.Economy.GatherLoop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSEconomyGatherLoopTest::RunTest(const FString& Parameters)
{
	HeroRTSEconomyTest::FTestWorld W;
	AHeroRTSPlayerState* Player = W.Spawn<AHeroRTSPlayerState>();
	Player->SetTeamId(0);
	W.SpawnDropOff(0, FVector::ZeroVector);
	AResourceNode* Tree = W.SpawnNode(EHeroResource::Wood, 15, FVector(100.f, 0.f, 0.f));
	AHeroWorker* Worker = W.Spawn<AHeroWorker>(FVector(50.f, 0.f, 0.f));
	if (!TestNotNull(TEXT("Worker spawned"), Worker))
	{
		return false;
	}
	Worker->SetOwningPlayer(Player);
	const int32 Load = Worker->GetCarryCapacity();

	AResourceHUD* HUD = W.Spawn<AResourceHUD>();
	HUD->BindToPlayerState(Player);

	// Idle -> finds the tree -> in range -> gathers one load.
	Worker->StepGather(0.f);
	TestTrue(TEXT("Idle worker heads for the tree"), Worker->GetWorkerState() == EWorkerState::MovingToNode);
	Worker->StepGather(0.f);
	TestTrue(TEXT("In range, it gathers"), Worker->GetWorkerState() == EWorkerState::Gathering);
	Worker->StepGather(Worker->GetGatherSeconds() * 0.5f);
	TestEqual(TEXT("Half a gather carries nothing yet"), Worker->GetCarried().Wood, 0);
	Worker->StepGather(Worker->GetGatherSeconds() * 0.5f);
	TestEqual(TEXT("Full gather fills the load"), Worker->GetCarried().Wood, FMath::Min(Load, 15));
	TestTrue(TEXT("Loaded worker returns"), Worker->GetWorkerState() == EWorkerState::Returning);
	TestEqual(TEXT("Nothing credited before delivery"), Player->GetResources().Wood, 0);

	Worker->StepGather(0.f);
	TestEqual(TEXT("Delivery credits the player"), Player->GetResources().Wood, FMath::Min(Load, 15));
	TestEqual(TEXT("Delivery empties the worker"), Worker->GetCarried().Wood, 0);
	TestEqual(TEXT("HUD follows OnResourcesChanged"), HUD->GetShownResources().Wood, FMath::Min(Load, 15));
	TestTrue(TEXT("HUD text shows wood"), HUD->GetCountsText().Contains(FString::Printf(TEXT("Wood %d"), FMath::Min(Load, 15))));

	// Keep going until the tree is gone: all 15 wood ends up with the player, and the worker idles.
	HeroRTSEconomyTest::RunOneTrip(Worker);
	HeroRTSEconomyTest::RunOneTrip(Worker);
	TestFalse(TEXT("Tree used up"), IsValid(Tree));
	TestEqual(TEXT("All wood delivered"), Player->GetResources().Wood, 15);
	TestEqual(TEXT("No stone from a tree"), Player->GetResources().Stone, 0);
	TestTrue(TEXT("No nodes left, worker idles"), Worker->GetWorkerState() == EWorkerState::Idle);
	TestEqual(TEXT("HUD shows the total"), HUD->GetShownResources().Wood, 15);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSEconomyTeamTest, "HeroRTS.Economy.DropOffTeam",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSEconomyTeamTest::RunTest(const FString& Parameters)
{
	HeroRTSEconomyTest::FTestWorld W;
	AHeroRTSPlayerState* Player = W.Spawn<AHeroRTSPlayerState>();
	Player->SetTeamId(0);
	W.SpawnDropOff(1, FVector::ZeroVector); // enemy town hall only
	AResourceNode* Rock = W.SpawnNode(EHeroResource::Stone, 100, FVector(100.f, 0.f, 0.f));
	AHeroWorker* Worker = W.Spawn<AHeroWorker>(FVector(50.f, 0.f, 0.f));
	Worker->SetOwningPlayer(Player);

	TestNull(TEXT("No drop-off for team 0"), UResourceDropOffComponent::FindNearest(W.World, FVector::ZeroVector, 0));

	Worker->OrderGather(Rock);
	TestTrue(TEXT("Ordered worker heads for the rock"), Worker->GetWorkerState() == EWorkerState::MovingToNode);
	HeroRTSEconomyTest::RunOneTrip(Worker);
	TestEqual(TEXT("Worker keeps its load without a friendly town hall"), Worker->GetCarried().Stone, Worker->GetCarryCapacity());
	TestEqual(TEXT("Enemy town hall credits nothing"), Player->GetResources().Stone, 0);

	W.SpawnDropOff(0, FVector::ZeroVector);
	Worker->StepGather(0.f);
	TestEqual(TEXT("Friendly town hall takes the stone"), Player->GetResources().Stone, Worker->GetCarryCapacity());

	Worker->OrderStop();
	TestTrue(TEXT("Stopped worker idles"), Worker->GetWorkerState() == EWorkerState::Idle);
	Worker->StepGather(1.f);
	TestTrue(TEXT("Stopped worker stays idle"), Worker->GetWorkerState() == EWorkerState::Idle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSEconomyTownHallTest, "HeroRTS.Economy.TownHallDropOff",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSEconomyTownHallTest::RunTest(const FString& Parameters)
{
	HeroRTSEconomyTest::FTestWorld W;
	const FTransform At(FVector(0.f, 0.f, 400.f));
	AHeroTownHall* Hall = W.World->SpawnActorDeferred<AHeroTownHall>(AHeroTownHall::StaticClass(), At, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Hall->SetTeamId(2);
	Hall->FinishSpawning(At);
	if (!Hall->HasActorBegunPlay())
	{
		Hall->DispatchBeginPlay();
	}

	UResourceDropOffComponent* DropOff = UResourceDropOffComponent::FindNearest(W.World, FVector::ZeroVector, 2);
	TestTrue(TEXT("Town hall is a drop-off for its team"), DropOff && DropOff->GetOwner() == Hall);
	TestNull(TEXT("Not for another team"), UResourceDropOffComponent::FindNearest(W.World, FVector::ZeroVector, 0));

	const FTransform EnemyAt(FVector(3000.f, 0.f, 400.f));
	AHeroTower* Enemy = W.World->SpawnActorDeferred<AHeroTower>(AHeroTower::StaticClass(), EnemyAt, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Enemy->SetTeamId(1);
	Enemy->FinishSpawning(EnemyAt);
	UGameplayStatics::ApplyDamage(Hall, Hall->GetMaxHealth() * 2.f, nullptr, Enemy, UDamageType::StaticClass());
	TestTrue(TEXT("Town hall razed"), Hall->IsDestroyed());
	TestNull(TEXT("Razed town hall takes no deliveries"), UResourceDropOffComponent::FindNearest(W.World, FVector::ZeroVector, 2));
	return true;
}

#endif
