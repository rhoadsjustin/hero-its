#include "Misc/AutomationTest.h"
#include "Buildings/HeroBarracks.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/HeroRTSPlayerState.h"
#include "Units/ArmyCommandComponent.h"
#include "Units/ArmySubsystem.h"
#include "Units/HeroUnit.h"
#include "Units/UnitTeams.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace HeroRTSArmyTest
{
	/** A bare game world for one test; destroyed when this goes out of scope. */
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

		AHeroRTSPlayerState* SpawnPlayer(uint8 Team, int32 HeroLevel)
		{
			AHeroRTSPlayerState* PS = World->SpawnActor<AHeroRTSPlayerState>();
			PS->SetTeamId(Team);
			PS->SetHeroLevel(HeroLevel);
			return PS;
		}

		FTransform Spot(int32 Index) const
		{
			return FTransform(FVector(Index * 300.f, 0.f, 100.f));
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSArmyCapFormulaTest, "HeroRTS.Army.CapFormula",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSArmyCapFormulaTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Level 1 gives the base cap"), UArmySubsystem::ComputeArmyCap(1, 4, 2, 40), 4);
	TestEqual(TEXT("Each level adds the per-level amount"), UArmySubsystem::ComputeArmyCap(3, 4, 2, 40), 8);
	TestEqual(TEXT("Level below 1 counts as 1"), UArmySubsystem::ComputeArmyCap(0, 4, 2, 40), 4);
	TestEqual(TEXT("Cap stops at the maximum"), UArmySubsystem::ComputeArmyCap(100, 4, 2, 40), 40);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSArmyCapFollowsHeroLevelTest, "HeroRTS.Army.CapFollowsHeroLevel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSArmyCapFollowsHeroLevelTest::RunTest(const FString& Parameters)
{
	HeroRTSArmyTest::FTestWorld T;
	UArmySubsystem* Army = T.World->GetSubsystem<UArmySubsystem>();
	if (!TestNotNull(TEXT("Army subsystem exists in game worlds"), Army))
	{
		return false;
	}

	AHeroRTSPlayerState* PS = T.SpawnPlayer(0, 1);
	int32 ChangedBroadcasts = 0;
	Army->OnArmyChanged.AddLambda([&ChangedBroadcasts](AHeroRTSPlayerState*) { ++ChangedBroadcasts; });

	const int32 Cap1 = Army->GetArmyCap(PS);
	TestTrue(TEXT("Level 1 cap is positive"), Cap1 > 0);
	for (int32 i = 0; i < Cap1; ++i)
	{
		TestNotNull(TEXT("Spawn under the cap"), Army->SpawnUnitFor(PS, AHeroUnit::StaticClass(), T.Spot(i)));
	}
	TestEqual(TEXT("Army size counts spawned units"), Army->GetArmySize(PS), Cap1);
	TestFalse(TEXT("At the cap, no more units"), Army->CanAddUnit(PS));
	TestNull(TEXT("Spawn at the cap is refused"), Army->SpawnUnitFor(PS, AHeroUnit::StaticClass(), T.Spot(50)));

	const int32 BroadcastsBefore = ChangedBroadcasts;
	PS->SetHeroLevel(2);
	TestTrue(TEXT("Hero level up raises the cap"), Army->GetArmyCap(PS) > Cap1);
	TestTrue(TEXT("Level up is announced"), ChangedBroadcasts > BroadcastsBefore);
	TestNotNull(TEXT("Room for one more after levelling"), Army->SpawnUnitFor(PS, AHeroUnit::StaticClass(), T.Spot(60)));

	AHeroRTSPlayerState* Other = T.SpawnPlayer(1, 1);
	TestEqual(TEXT("Another player's army is separate"), Army->GetArmySize(Other), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSUnitDamageTest, "HeroRTS.Army.UnitDamageAndDeath",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSUnitDamageTest::RunTest(const FString& Parameters)
{
	HeroRTSArmyTest::FTestWorld T;
	UArmySubsystem* Army = T.World->GetSubsystem<UArmySubsystem>();
	AHeroRTSPlayerState* PS = T.SpawnPlayer(0, 1);

	AHeroUnit* Mine = Army->SpawnUnitFor(PS, AHeroUnit::StaticClass(), T.Spot(0));
	AHeroUnit* Ally = Army->SpawnUnitFor(PS, AHeroUnit::StaticClass(), T.Spot(1));
	AHeroUnit* Enemy = Army->SpawnUnitForTeam(1, AHeroUnit::StaticClass(), T.Spot(2));
	if (!TestNotNull(TEXT("Units spawned"), Mine) || !Ally || !Enemy)
	{
		return false;
	}

	TestTrue(TEXT("Unit copies its owner's team"), Mine->GetTeamId() == 0);
	TestTrue(TEXT("Team helper reads units"), HeroRTSTeams::GetTeamOf(Enemy) == 1);
	TestTrue(TEXT("Team helper reads player states"), HeroRTSTeams::GetTeamOf(PS) == 0);
	TestEqual(TEXT("Starts at full health"), Mine->GetHealth(), Mine->GetMaxHealth());

	TestEqual(TEXT("Friendly fire does nothing"), Mine->TakeDamage(50.f, FDamageEvent(), nullptr, Ally), 0.f);
	TestEqual(TEXT("Health unchanged after friendly hit"), Mine->GetHealth(), Mine->GetMaxHealth());

	Mine->TakeDamage(10.f, FDamageEvent(), nullptr, Enemy);
	TestEqual(TEXT("Enemy hit lowers health"), Mine->GetHealth(), Mine->GetMaxHealth() - 10.f);
	TestTrue(TEXT("Idle unit hits back"), Mine->GetOrder().Type == EHeroUnitOrderType::Attack);
	TestTrue(TEXT("...at its attacker"), Mine->GetOrder().Target.Get() == Enemy);

	bool bDiedFired = false;
	Mine->OnUnitDied.AddLambda([&bDiedFired](AHeroUnit*, AController*) { bDiedFired = true; });
	int32 AnyDied = 0;
	Army->OnAnyUnitDied.AddLambda([&AnyDied](AHeroUnit*, AController*) { ++AnyDied; });
	Mine->TakeDamage(10000.f, FDamageEvent(), nullptr, Enemy);
	TestTrue(TEXT("Lethal damage kills"), Mine->IsDead());
	TestTrue(TEXT("Death is announced"), bDiedFired);
	TestEqual(TEXT("Subsystem hears each death once"), AnyDied, 1);
	Mine->TakeDamage(10.f, FDamageEvent(), nullptr, Enemy);
	TestEqual(TEXT("Hitting a corpse doesn't die again"), AnyDied, 1);
	TestEqual(TEXT("Dead units leave the army count"), Army->GetArmySize(PS), 1);
	TestFalse(TEXT("Dead units are not targets"), AHeroUnit::IsAliveTarget(Mine));
	TestFalse(TEXT("Dead units take no orders"), Mine->OrderMove(FVector::ZeroVector));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSArmyOrdersTest, "HeroRTS.Army.Orders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSArmyOrdersTest::RunTest(const FString& Parameters)
{
	HeroRTSArmyTest::FTestWorld T;
	UArmySubsystem* Army = T.World->GetSubsystem<UArmySubsystem>();
	AHeroRTSPlayerState* PS = T.SpawnPlayer(0, 1);
	AHeroRTSPlayerState* Rival = T.SpawnPlayer(1, 1);

	AHeroUnit* A = Army->SpawnUnitFor(PS, AHeroUnit::StaticClass(), T.Spot(0));
	AHeroUnit* B = Army->SpawnUnitFor(PS, AHeroUnit::StaticClass(), T.Spot(1));
	AHeroUnit* Theirs = Army->SpawnUnitFor(Rival, AHeroUnit::StaticClass(), T.Spot(2));
	if (!TestNotNull(TEXT("Units spawned"), A) || !B || !Theirs)
	{
		return false;
	}

	// Ownership filter: a player can't command someone else's units, or one unit twice.
	TArray<AHeroUnit*> Listed = { A, Theirs, A, nullptr, B };
	UArmyCommandComponent::FilterCommandableUnits(Listed, PS);
	TestEqual(TEXT("Only own units, each once"), Listed.Num(), 2);

	const FVector Goal(2000.f, 500.f, 0.f);
	const int32 Moved = UArmyCommandComponent::ExecuteOrder(PS, { A, B, Theirs }, Goal, nullptr, 160.f);
	TestEqual(TEXT("Move order reaches own units only"), Moved, 2);
	TestTrue(TEXT("A is moving"), A->GetOrder().Type == EHeroUnitOrderType::Move);
	TestTrue(TEXT("Rival unit ignored the order"), Theirs->GetOrder().Type == EHeroUnitOrderType::Idle);
	TestTrue(TEXT("Units get separate spots"), !A->GetOrder().Location.Equals(B->GetOrder().Location));
	TestTrue(TEXT("Spots are near the click"), FVector::Dist2D(A->GetOrder().Location, Goal) < 400.f);

	const int32 Attacking = UArmyCommandComponent::ExecuteOrder(PS, { A, B }, Theirs->GetActorLocation(), Theirs, 160.f);
	TestEqual(TEXT("Right-click on an enemy attacks"), Attacking, 2);
	TestTrue(TEXT("A attacks"), A->GetOrder().Type == EHeroUnitOrderType::Attack);
	TestTrue(TEXT("...the clicked enemy"), A->GetOrder().Target.Get() == Theirs);

	const int32 OnFriend = UArmyCommandComponent::ExecuteOrder(PS, { A }, B->GetActorLocation(), B, 160.f);
	TestEqual(TEXT("Right-click on a friend is a move"), OnFriend, 1);
	TestTrue(TEXT("A moves to the friend"), A->GetOrder().Type == EHeroUnitOrderType::Move);
	TestFalse(TEXT("Units refuse to attack friends"), A->OrderAttack(B));
	TestFalse(TEXT("Units refuse to attack themselves"), A->OrderAttack(A));

	A->OrderStop();
	TestTrue(TEXT("Stop makes the unit idle"), A->GetOrder().Type == EHeroUnitOrderType::Idle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSArmyBarracksCapTest, "HeroRTS.Army.BarracksRespectsCap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSArmyBarracksCapTest::RunTest(const FString& Parameters)
{
	HeroRTSArmyTest::FTestWorld T;
	UArmySubsystem* Army = T.World->GetSubsystem<UArmySubsystem>();
	AHeroRTSPlayerState* PS = T.SpawnPlayer(0, 1);
	PS->AddResources(FResourceAmount(100000, 100000));

	AHeroBarracks* Barracks = T.World->SpawnActor<AHeroBarracks>(FVector(0.f, 0.f, 250.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Barracks spawned"), Barracks))
	{
		return false;
	}
	Barracks->SetOwningPlayer(PS);
	Barracks->SetUnitClass(AHeroUnit::StaticClass());

	// One unit already in the field, so the queue only has room for cap - 1.
	TestNotNull(TEXT("Field unit"), Army->SpawnUnitFor(PS, AHeroUnit::StaticClass(), T.Spot(10)));
	const int32 Cap = Army->GetArmyCap(PS);
	for (int32 i = 1; i < Cap; ++i)
	{
		TestTrue(TEXT("Queue under the cap"), Barracks->QueueUnit() == EBarracksTrainResult::Queued);
	}
	TestEqual(TEXT("Queued units are counted"), Army->CountQueuedUnits(PS), Cap - 1);
	TestTrue(TEXT("Queue refuses at the cap"), Barracks->QueueUnit() == EBarracksTrainResult::ArmyCapReached);

	PS->SetHeroLevel(2);
	TestTrue(TEXT("Hero level up makes room"), Barracks->QueueUnit() == EBarracksTrainResult::Queued);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSArmyFormationTest, "HeroRTS.Army.Formation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSArmyFormationTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("No units, no spots"), UArmyCommandComponent::ComputeFormationOffsets(0, 100.f).Num(), 0);
	const TArray<FVector> One = UArmyCommandComponent::ComputeFormationOffsets(1, 100.f);
	TestTrue(TEXT("One unit goes to the click"), One.Num() == 1 && One[0].IsNearlyZero());

	for (int32 Count : { 2, 5, 9, 10 })
	{
		const TArray<FVector> Offsets = UArmyCommandComponent::ComputeFormationOffsets(Count, 100.f);
		TestEqual(FString::Printf(TEXT("%d spots"), Count), Offsets.Num(), Count);
		FVector Sum = FVector::ZeroVector;
		float MinGap = TNumericLimits<float>::Max();
		for (int32 i = 0; i < Offsets.Num(); ++i)
		{
			Sum += Offsets[i];
			for (int32 j = i + 1; j < Offsets.Num(); ++j)
			{
				MinGap = FMath::Min(MinGap, FVector::Dist(Offsets[i], Offsets[j]));
			}
		}
		TestTrue(FString::Printf(TEXT("%d spots are spaced out"), Count), MinGap >= 99.f);
		TestTrue(FString::Printf(TEXT("%d spots are centred on the click"), Count), (Sum / Count).Size() < 60.f);
	}
	return true;
}

#endif
