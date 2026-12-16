// Tests for the fixes from the milestone 1 play-test: worker training and re-tasking, tower kills
// and dummy XP, hero damage against buildings.

#include "Misc/AutomationTest.h"

#include "Abilities/WarlordCombatLibrary.h"
#include "Abilities/WarlordCombatSettings.h"
#include "Buildings/HeroTownHall.h"
#include "Components/BoxComponent.h"
#include "Economy/HeroWorker.h"
#include "Economy/ResourceDropOffComponent.h"
#include "Economy/ResourceNode.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/HeroRTSGameMode.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerController.h"
#include "Progression/HeroProgressionComponent.h"
#include "Progression/HeroRTSProgressionSettings.h"
#include "Progression/ProgressionStandIns.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace HeroRTSGapTests
{
	/** A throwaway game world with flat ground at Z = 0; destroyed when it goes out of scope. */
	struct FTestWorld
	{
		UWorld* World = nullptr;

		FTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);

			AActor* Ground = World->SpawnActor<AActor>();
			UBoxComponent* Box = NewObject<UBoxComponent>(Ground, TEXT("Ground"));
			Box->SetBoxExtent(FVector(5000.f, 5000.f, 50.f));
			Box->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Ground->SetRootComponent(Box);
			Box->RegisterComponent();
			Box->SetWorldLocation(FVector(0.f, 0.f, -50.f));
			for (int32 i = 0; i < 2; ++i)
			{
				World->Tick(LEVELTICK_All, 1.f / 60.f);
			}
		}

		~FTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		template <typename T>
		T* Spawn(const FVector& Location = FVector::ZeroVector, AActor* Owner = nullptr)
		{
			FActorSpawnParameters Params;
			Params.Owner = Owner;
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

		template <typename T>
		T* SpawnBuilding(uint8 Team, const FVector& Location, AHeroRTSPlayerState* Owner = nullptr)
		{
			const FTransform Transform(Location);
			T* Building = World->SpawnActorDeferred<T>(T::StaticClass(), Transform, nullptr, nullptr,
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			Building->SetOwningPlayer(Owner);
			Building->SetTeamId(Team);
			Building->FinishSpawning(Transform);
			return Building;
		}
	};
}

// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSWorkerSwitchesResourceTest, "HeroRTS.Economy.WorkerSwitchesResource",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSWorkerSwitchesResourceTest::RunTest(const FString& Parameters)
{
	HeroRTSGapTests::FTestWorld W;
	AHeroRTSPlayerState* Player = W.Spawn<AHeroRTSPlayerState>();
	Player->SetTeamId(0);
	AActor* Hall = W.Spawn<AActor>();
	UResourceDropOffComponent* DropOff = NewObject<UResourceDropOffComponent>(Hall);
	DropOff->SetTeamId(0);
	DropOff->RegisterComponent();

	AResourceNode* Tree = W.SpawnNode(EHeroResource::Wood, 10, FVector(100.f, 0.f, 0.f));
	AResourceNode* Rock = W.SpawnNode(EHeroResource::Stone, 50, FVector(0.f, 100.f, 0.f));
	AHeroWorker* Worker = W.Spawn<AHeroWorker>(FVector(50.f, 0.f, 0.f));
	if (!TestNotNull(TEXT("Worker spawned"), Worker))
	{
		return false;
	}
	Worker->SetOwningPlayer(Player);
	Worker->OrderGather(Tree);

	// Use up the tree: one load of 10.
	for (int32 Step = 0; Step < 8 && IsValid(Tree); ++Step)
	{
		Worker->StepGather(Worker->GetGatherSeconds());
	}
	TestFalse(TEXT("Tree used up"), IsValid(Tree));

	// Deliver, then it should move on to the stone instead of idling.
	for (int32 Step = 0; Step < 4; ++Step)
	{
		Worker->StepGather(Worker->GetGatherSeconds());
	}
	TestEqual(TEXT("Wood delivered"), Player->GetResources().Wood, 10);
	TestTrue(TEXT("Worker is not idle"), Worker->GetWorkerState() != EWorkerState::Idle);
	TestTrue(TEXT("Worker switched to stone"), Worker->GetWorkingResource() == EHeroResource::Stone);
	for (int32 Step = 0; Step < 8; ++Step)
	{
		Worker->StepGather(Worker->GetGatherSeconds());
	}
	TestTrue(TEXT("Stone comes in"), Player->GetResources().Stone > 0);
	TestTrue(TEXT("Rock was mined"), !IsValid(Rock) || Rock->GetRemaining() < 50);
	return true;
}

// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSTownHallWorkersTest, "HeroRTS.Buildings.TownHallTrainsWorkers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSTownHallWorkersTest::RunTest(const FString& Parameters)
{
	HeroRTSGapTests::FTestWorld W;
	AHeroRTSPlayerState* Player = W.Spawn<AHeroRTSPlayerState>();
	Player->SetTeamId(2);
	W.SpawnNode(EHeroResource::Wood, 100, FVector(-1500.f, 0.f, 50.f));
	W.SpawnNode(EHeroResource::Stone, 100, FVector(-1500.f, 600.f, 50.f));
	AHeroTownHall* TownHall = W.SpawnBuilding<AHeroTownHall>(2, FVector(0.f, 0.f, 350.f), Player);
	const FResourceAmount Cost = TownHall->GetWorkerCost();

	TestTrue(TEXT("Broke player cannot train a worker"), TownHall->QueueWorker() == EBarracksTrainResult::CannotAfford);
	Player->AddResources(FResourceAmount(Cost.Wood * 2, Cost.Stone * 2));
	TestTrue(TEXT("First worker queued"), TownHall->QueueWorker() == EBarracksTrainResult::Queued);
	TestTrue(TEXT("Second worker queued"), TownHall->QueueWorker() == EBarracksTrainResult::Queued);
	TestEqual(TEXT("Queue holds two"), TownHall->GetWorkerQueueLength(), 2);
	TestEqual(TEXT("Both paid for"), Player->GetResources().Wood, 0);

	AHeroWorker* First = TownHall->FinishCurrentWorker();
	AHeroWorker* Second = TownHall->FinishCurrentWorker();
	if (!TestNotNull(TEXT("First worker out"), First) || !TestNotNull(TEXT("Second worker out"), Second))
	{
		return false;
	}
	TestTrue(TEXT("Worker belongs to the player"), First->GetOwningPlayer() == Player);
	TestEqual(TEXT("Worker on the town hall's team"), (int32)First->GetTeamId(), 2);
	TestTrue(TEXT("Worker went to work"), First->GetWorkerState() != EWorkerState::Idle);
	TestTrue(TEXT("Second worker takes the other resource"), First->GetWorkingResource() != Second->GetWorkingResource());
	TestEqual(TEXT("Team worker count"), AHeroTownHall::CountWorkers(W.World, 2), 2);
	TestEqual(TEXT("Queue empty"), TownHall->GetWorkerQueueLength(), 0);
	return true;
}

// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSDummyXPCapTest, "HeroRTS.Progression.DummyXPCap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSDummyXPCapTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());

	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	AHeroRTSGameMode* GM = World->SpawnActor<AHeroRTSGameMode>();
	APlayerController* PC = World->SpawnActor<APlayerController>();
	AHeroRTSPlayerState* PS = World->SpawnActor<AHeroRTSPlayerState>();
	ATargetDummy* Dummy = World->SpawnActor<ATargetDummy>();
	ADefaultPawn* EnemyUnit = World->SpawnActor<ADefaultPawn>();

	if (GM && PC && PS && Dummy && EnemyUnit)
	{
		PC->SetPlayerState(PS);
		PS->SetTeamId(0);
		UHeroProgressionComponent* Progression = UHeroProgressionComponent::FindOrAdd(PS);

		GM->ReportKill(Dummy, PC);
		TestEqual(TEXT("Dummies give XP at level 1"), Progression->GetXP(), Settings->XPForTargetDummy);

		if (Settings->TargetDummyMaxHeroLevel > 0)
		{
			PS->SetHeroLevel(Settings->TargetDummyMaxHeroLevel);
			const int32 Before = Progression->GetXP();
			GM->ReportKill(Dummy, PC);
			TestEqual(TEXT("No dummy XP from the cap level on"), Progression->GetXP(), Before);
			GM->ReportKill(EnemyUnit, PC);
			TestEqual(TEXT("Real enemies still give XP"), Progression->GetXP(), Before + Settings->XPForUnit);
		}

		// Tower shots pass no instigating controller, so a tower kill reaches ReportKill without one.
		const int32 BeforeTower = Progression->GetXP();
		GM->ReportKill(EnemyUnit, nullptr);
		TestEqual(TEXT("A kill with no instigator gives nobody XP"), Progression->GetXP(), BeforeTower);
	}

	TestTrue(TEXT("Heroes do reduced damage to buildings"),
		UWarlordCombatSettings::Get().GetWeaponForAge(EFactionAge::Age2).BuildingDamageMultiplier < 1.f);
	TestEqual(TEXT("Non-heroes do full damage to buildings"), UWarlordCombatLibrary::GetBuildingDamageMultiplier(EnemyUnit), 1.f);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
