#include "Misc/AutomationTest.h"

#include "Buildings/BuildingPlacementRules.h"
#include "Buildings/BuildingTeams.h"
#include "Buildings/HeroBarracks.h"
#include "Buildings/HeroTower.h"
#include "Buildings/HeroTownHall.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/DefaultPawn.h"
#include "Kismet/GameplayStatics.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace HeroBuildingTests
{
	/** A throwaway game world with a flat 100 m square of ground whose top is at Z = 0. */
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
			Settle();
		}

		~FTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		/** Ticks a couple of frames so new collision shows up in scene queries. */
		void Settle()
		{
			for (int32 i = 0; i < 2; ++i)
			{
				World->Tick(LEVELTICK_All, 1.f / 60.f);
			}
		}

		AHeroRTSPlayerState* MakePlayer(uint8 Team, const FResourceAmount& Start = FResourceAmount())
		{
			AHeroRTSPlayerState* PS = World->SpawnActor<AHeroRTSPlayerState>();
			PS->SetTeamId(Team);
			PS->AddResources(Start);
			return PS;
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

	static void Hit(AActor* Target, float Amount, AActor* Causer)
	{
		UGameplayStatics::ApplyDamage(Target, Amount, nullptr, Causer, UDamageType::StaticClass());
	}
}

using namespace HeroBuildingTests;

// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSBuildingHealthTest, "HeroRTS.Buildings.Health",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSBuildingHealthTest::RunTest(const FString& Parameters)
{
	FTestWorld W;
	AHeroTower* Tower = W.SpawnBuilding<AHeroTower>(1, FVector(0, 0, 400));
	AHeroTower* Friend = W.SpawnBuilding<AHeroTower>(1, FVector(3000, 0, 400));
	AHeroTower* Enemy = W.SpawnBuilding<AHeroTower>(2, FVector(-3000, 0, 400));

	TestTrue(TEXT("Starts at full health"), Tower->GetHealth() > 0.f && Tower->GetHealth() == Tower->GetMaxHealth());

	int32 DestroyedEvents = 0;
	Tower->OnBuildingDestroyed.AddLambda([&DestroyedEvents](AHeroBuilding*) { ++DestroyedEvents; });

	Hit(Tower, 100.f, Friend);
	TestEqual(TEXT("Own team does no damage"), Tower->GetHealth(), Tower->GetMaxHealth());

	Hit(Tower, 100.f, Enemy);
	TestEqual(TEXT("Enemy damage lands"), Tower->GetHealth(), Tower->GetMaxHealth() - 100.f);

	Hit(Tower, Tower->GetMaxHealth() * 2.f, Enemy);
	TestEqual(TEXT("Health floors at zero"), Tower->GetHealth(), 0.f);
	TestTrue(TEXT("Destroyed"), Tower->IsDestroyed());
	TestEqual(TEXT("Destroyed event fires once"), DestroyedEvents, 1);

	Hit(Tower, 50.f, Enemy);
	TestEqual(TEXT("No events after destruction"), DestroyedEvents, 1);
	TestTrue(TEXT("Removal scheduled"), Tower->GetLifeSpan() > 0.f);
	return true;
}

// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSBuildingPlacementTest, "HeroRTS.Buildings.Placement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSBuildingPlacementTest::RunTest(const FString& Parameters)
{
	using namespace HeroBuildingPlacement;

	FTestWorld W;
	UWorld* World = W.World;
	AHeroRTSPlayerState* Player = W.MakePlayer(0);
	const FResourceAmount HallCost = AHeroBuilding::GetCostOf(AHeroTownHall::StaticClass());
	const FResourceAmount BarracksCost = AHeroBuilding::GetCostOf(AHeroBarracks::StaticClass());
	EBuildingPlaceResult Result;

	TestTrue(TEXT("Town hall costs something"), HallCost.Wood > 0 || HallCost.Stone > 0);

	TestNull(TEXT("Broke player cannot build"), Place(World, Player, AHeroTownHall::StaticClass(), FVector::ZeroVector, 0.f, Result));
	TestTrue(TEXT("Reason: cannot afford"), Result == EBuildingPlaceResult::CannotAfford);

	TestNull(TEXT("Barracks before town hall"), Place(World, Player, AHeroBarracks::StaticClass(), FVector(2000, 0, 0), 0.f, Result));
	TestTrue(TEXT("Reason: needs town hall"), Result == EBuildingPlaceResult::NeedsTownHall);

	Player->AddResources(FResourceAmount(HallCost.Wood * 2 + BarracksCost.Wood * 2, HallCost.Stone * 2 + BarracksCost.Stone * 2));
	const FResourceAmount Before = Player->GetResources();

	AHeroTownHall* Hall = Cast<AHeroTownHall>(Place(World, Player, AHeroTownHall::StaticClass(), FVector(10, -20, 0), 0.f, Result));
	TestNotNull(TEXT("Town hall placed"), Hall);
	TestTrue(TEXT("Reason: ok"), Result == EBuildingPlaceResult::Ok);
	if (!Hall)
	{
		return false;
	}
	TestEqual(TEXT("Wood paid"), Player->GetResources().Wood, Before.Wood - HallCost.Wood);
	TestEqual(TEXT("Stone paid"), Player->GetResources().Stone, Before.Stone - HallCost.Stone);
	TestTrue(TEXT("Team copied from owner"), Hall->GetTeamId() == Player->GetTeamId());
	TestTrue(TEXT("Snapped to grid"), FMath::IsNearlyZero(Hall->GetActorLocation().X) && FMath::IsNearlyZero(Hall->GetActorLocation().Y));
	TestEqual(TEXT("Sits on the ground"), Hall->GetActorLocation().Z, Hall->GetFootprintExtent().Z, 1.0);
	TestTrue(TEXT("Found as the team's town hall"), AHeroTownHall::FindTownHallForTeam(World, 0) == Hall);
	W.Settle();

	TestNull(TEXT("Second town hall refused"), Place(World, Player, AHeroTownHall::StaticClass(), FVector(-3000, 0, 0), 0.f, Result));
	TestTrue(TEXT("Reason: town hall limit"), Result == EBuildingPlaceResult::TownHallLimit);

	const FResourceAmount BeforeBlocked = Player->GetResources();
	TestNull(TEXT("Overlapping the town hall refused"), Place(World, Player, AHeroBarracks::StaticClass(), FVector(700, 0, 0), 0.f, Result));
	TestTrue(TEXT("Reason: blocked or bad ground"), Result == EBuildingPlaceResult::Blocked || Result == EBuildingPlaceResult::BadGround);
	TestEqual(TEXT("Refused placement costs nothing"), Player->GetResources().Wood, BeforeBlocked.Wood);

	TestNull(TEXT("Off the map refused"), Place(World, Player, AHeroBarracks::StaticClass(), FVector(100000, 0, 0), 0.f, Result));
	TestTrue(TEXT("Reason: bad ground"), Result == EBuildingPlaceResult::BadGround);

	AHeroBuilding* Barracks = Place(World, Player, AHeroBarracks::StaticClass(), FVector(2000, 0, 0), 90.f, Result);
	TestNotNull(TEXT("Barracks placed in the open"), Barracks);
	if (Barracks)
	{
		TestEqual(TEXT("Rotation kept"), Barracks->GetActorRotation().Yaw, 90.0, 0.1);
	}

	TestEqual(TEXT("Yaw snaps to 90"), SnapYaw(100.f), 90.f, 0.01f);

	// The enemy has no town hall, so their tower is refused even with resources.
	AHeroRTSPlayerState* Enemy = W.MakePlayer(1, FResourceAmount(10000, 10000));
	TestNull(TEXT("Enemy tower without a town hall"), Place(World, Enemy, AHeroTower::StaticClass(), FVector(-3000, 0, 0), 0.f, Result));
	TestTrue(TEXT("Reason: needs town hall (per team)"), Result == EBuildingPlaceResult::NeedsTownHall);
	return true;
}

// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSBarracksTrainTest, "HeroRTS.Buildings.BarracksTrain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSBarracksTrainTest::RunTest(const FString& Parameters)
{
	FTestWorld W;
	AHeroRTSPlayerState* Player = W.MakePlayer(3);
	AHeroBarracks* Barracks = W.SpawnBuilding<AHeroBarracks>(3, FVector(0, 0, 250), Player);
	AHeroTower* EnemyTower = W.SpawnBuilding<AHeroTower>(4, FVector(5000, 0, 400));
	const FResourceAmount UnitCost = Barracks->GetUnitCost();

	TestTrue(TEXT("Barracks takes the owner's team"), Barracks->GetTeamId() == 3);

	if (Barracks->QueueUnit() == EBarracksTrainResult::NoUnitClass)
	{
		TestEqual(TEXT("No unit class costs nothing"), Player->GetResources().Wood, 0);
	}
	Barracks->SetUnitClass(ADefaultPawn::StaticClass());

	TestTrue(TEXT("Broke player cannot train"), Barracks->QueueUnit() == EBarracksTrainResult::CannotAfford);

	Player->AddResources(FResourceAmount(UnitCost.Wood * 2, UnitCost.Stone * 2));

	AHeroBarracks::CanTrainUnit.BindLambda([](const AHeroBarracks*, const AHeroRTSPlayerState*) { return false; });
	TestTrue(TEXT("Army cap hook can refuse"), Barracks->QueueUnit() == EBarracksTrainResult::ArmyCapReached);
	AHeroBarracks::CanTrainUnit.Unbind();

	TestTrue(TEXT("First unit queued"), Barracks->QueueUnit() == EBarracksTrainResult::Queued);
	TestTrue(TEXT("Second unit queued"), Barracks->QueueUnit() == EBarracksTrainResult::Queued);
	TestTrue(TEXT("Third unit unaffordable"), Barracks->QueueUnit() == EBarracksTrainResult::CannotAfford);
	TestEqual(TEXT("Queue holds two"), Barracks->GetQueueLength(), 2);
	TestEqual(TEXT("Both units paid for"), Player->GetResources().Wood, 0);

	APawn* Trained = nullptr;
	Barracks->OnUnitTrained.AddLambda([&Trained](AHeroBarracks*, APawn* Unit) { Trained = Unit; });
	APawn* Unit = Barracks->FinishCurrentUnit();
	TestNotNull(TEXT("Unit spawned"), Unit);
	TestTrue(TEXT("Trained event carries the unit"), Trained == Unit);
	TestEqual(TEXT("Queue holds one"), Barracks->GetQueueLength(), 1);
	uint8 UnitTeam = 255;
	TestTrue(TEXT("Unit resolves to the owner's team"), HeroBuildingTeams::GetTeamOf(Unit, UnitTeam) && UnitTeam == 3);

	// Razing the barracks refunds the unit still in the queue.
	Hit(Barracks, Barracks->GetMaxHealth() + 1.f, EnemyTower);
	TestTrue(TEXT("Barracks destroyed"), Barracks->IsDestroyed());
	TestEqual(TEXT("Queued unit refunded"), Player->GetResources().Wood, UnitCost.Wood);
	TestEqual(TEXT("Queue cleared"), Barracks->GetQueueLength(), 0);
	return true;
}

// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSTowerTargetTest, "HeroRTS.Buildings.TowerTargeting",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSTowerTargetTest::RunTest(const FString& Parameters)
{
	FTestWorld W;
	AHeroTower* Tower = W.SpawnBuilding<AHeroTower>(0, FVector(0, 0, 400));
	// Out of range itself; only used to give the enemy pawn a team through its Owner.
	AHeroTower* EnemyBase = W.SpawnBuilding<AHeroTower>(1, FVector(4500, 4500, 400));
	const float Range = Tower->GetRange();

	FActorSpawnParameters FriendParams;
	FriendParams.Owner = Tower;
	ADefaultPawn* Friend = W.World->SpawnActor<ADefaultPawn>(FVector(Range * 0.2f, 0, 100), FRotator::ZeroRotator, FriendParams);

	FActorSpawnParameters EnemyParams;
	EnemyParams.Owner = EnemyBase;
	ADefaultPawn* Foe = W.World->SpawnActor<ADefaultPawn>(FVector(0, Range * 0.6f, 100), FRotator::ZeroRotator, EnemyParams);

	ADefaultPawn* Neutral = W.World->SpawnActor<ADefaultPawn>(FVector(-Range * 0.1f, 0, 100), FRotator::ZeroRotator);
	W.Settle();

	TestNotNull(TEXT("Pawns spawned"), Foe);
	TestTrue(TEXT("Tower and friend share a team"), !HeroBuildingTeams::AreEnemies(Tower, Friend));
	TestTrue(TEXT("Unknown team is never an enemy"), !HeroBuildingTeams::AreEnemies(Tower, Neutral));
	TestTrue(TEXT("Targets the enemy, not the closer friend or neutral"), Tower->FindTarget() == Foe);
	TestTrue(TEXT("Fires at the enemy"), Tower->FireOnce() == Foe);

	Foe->SetActorLocation(FVector(0, Range * 2.f, 100));
	W.Settle();
	TestNull(TEXT("Out of range is ignored"), Tower->FindTarget());
	return true;
}

#endif
