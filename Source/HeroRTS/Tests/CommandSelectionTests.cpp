#include "Misc/AutomationTest.h"
#include "Economy/HeroWorker.h"
#include "Economy/ResourceHUD.h"
#include "Economy/ResourceNode.h"
#include "Engine/Engine.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Units/ArmyCommandComponent.h"
#include "Units/ArmySubsystem.h"
#include "Units/HeroUnit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace HeroRTSCommandSelectionTest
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

		template <typename T>
		T* Spawn(const FVector& Location = FVector::ZeroVector)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<T>(T::StaticClass(), FTransform(Location), Params);
		}

		AHeroRTSPlayerState* SpawnPlayer(uint8 Team)
		{
			AHeroRTSPlayerState* PS = Spawn<AHeroRTSPlayerState>();
			PS->SetTeamId(Team);
			PS->SetHeroLevel(1);
			return PS;
		}

		AHeroWorker* SpawnWorker(AHeroRTSPlayerState* Owner, const FVector& Location)
		{
			AHeroWorker* Worker = Spawn<AHeroWorker>(Location);
			Worker->SetOwningPlayer(Owner);
			return Worker;
		}

		/** A plain controller for Player carrying a selection component, as on AHeroPlayerController. */
		UArmyCommandComponent* MakeCommander(AHeroRTSPlayerState* Player)
		{
			APlayerController* PC = Spawn<APlayerController>();
			PC->PlayerState = Player;
			UArmyCommandComponent* Command = NewObject<UArmyCommandComponent>(PC);
			Command->RegisterComponent();
			return Command;
		}
	};

	FHitResult HitOn(AActor* Actor)
	{
		FHitResult Hit;
		Hit.HitObjectHandle = FActorInstanceHandle(Actor);
		Hit.Location = Hit.ImpactPoint = Actor->GetActorLocation();
		Hit.bBlockingHit = true;
		return Hit;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSWorkerOrdersTest, "HeroRTS.Command.WorkerOrders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSWorkerOrdersTest::RunTest(const FString& Parameters)
{
	HeroRTSCommandSelectionTest::FTestWorld T;
	AHeroRTSPlayerState* Me = T.SpawnPlayer(0);
	AHeroRTSPlayerState* Rival = T.SpawnPlayer(1);
	AHeroWorker* A = T.SpawnWorker(Me, FVector(0.f, 0.f, 100.f));
	AHeroWorker* B = T.SpawnWorker(Me, FVector(300.f, 0.f, 100.f));
	AHeroWorker* Theirs = T.SpawnWorker(Rival, FVector(600.f, 0.f, 100.f));
	AResourceNode* Rock = T.Spawn<AResourceNode>(FVector(3000.f, 0.f, 0.f));
	if (!TestNotNull(TEXT("Workers spawned"), A) || !B || !Theirs || !Rock)
	{
		return false;
	}
	Rock->SetResourceType(EHeroResource::Stone);
	Rock->SetRemaining(100);

	TArray<AHeroWorker*> Listed = { A, Theirs, A, nullptr, B };
	UArmyCommandComponent::FilterCommandableWorkers(Listed, Me);
	TestEqual(TEXT("Only own workers, each once"), Listed.Num(), 2);

	// Right click on a node: gather there.
	const int32 Gathering = UArmyCommandComponent::ExecuteWorkerOrder(Me, { A, B, Theirs }, Rock->GetActorLocation(), Rock, 160.f);
	TestEqual(TEXT("Gather order reaches own workers only"), Gathering, 2);
	TestTrue(TEXT("A heads for the rock"), A->GetWorkerState() == EWorkerState::MovingToNode);
	TestTrue(TEXT("A now works stone"), A->GetWorkingResource() == EHeroResource::Stone);
	TestTrue(TEXT("Rival worker untouched"), Theirs->GetWorkerState() != EWorkerState::MovingToNode
		|| Theirs->GetWorkingResource() != EHeroResource::Stone);

	// Right click on the ground: walk there in a loose grid.
	const FVector Goal(2000.f, -1500.f, 100.f);
	const int32 Moved = UArmyCommandComponent::ExecuteWorkerOrder(Me, { A, B }, Goal, nullptr, 160.f);
	TestEqual(TEXT("Move order reaches both"), Moved, 2);
	TestTrue(TEXT("A walks to a point"), A->GetWorkerState() == EWorkerState::MovingToPoint);
	TestTrue(TEXT("Workers get separate spots"), !A->GetPointGoal().Equals(B->GetPointGoal()));
	TestTrue(TEXT("Spots are near the click"), FVector::Dist2D(A->GetPointGoal(), Goal) < 400.f);

	// Right click on an enemy: workers never attack, they walk there.
	UArmyCommandComponent::ExecuteWorkerOrder(Me, { A }, Theirs->GetActorLocation(), Theirs, 160.f);
	TestTrue(TEXT("Worker clicked onto an enemy just walks"), A->GetWorkerState() == EWorkerState::MovingToPoint);

	// Arriving ends the move; a parked worker waits instead of wandering off to gather.
	A->OrderMoveTo(A->GetActorLocation());
	A->StepGather(0.1f);
	TestTrue(TEXT("Worker at its point idles"), A->GetWorkerState() == EWorkerState::Idle);
	A->StepGather(0.1f);
	TestTrue(TEXT("Parked worker stays idle with a node nearby"), A->GetWorkerState() == EWorkerState::Idle);

	// Ordered back to work, it picks the node up again.
	UArmyCommandComponent::ExecuteWorkerOrder(Me, { A }, Rock->GetActorLocation(), Rock, 160.f);
	TestTrue(TEXT("Back to work"), A->GetWorkerState() == EWorkerState::MovingToNode);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSCommandSelectionTest, "HeroRTS.Command.Selection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSCommandSelectionTest::RunTest(const FString& Parameters)
{
	HeroRTSCommandSelectionTest::FTestWorld T;
	UArmySubsystem* Army = T.World->GetSubsystem<UArmySubsystem>();
	AHeroRTSPlayerState* Me = T.SpawnPlayer(0);
	AHeroRTSPlayerState* Rival = T.SpawnPlayer(1);
	UArmyCommandComponent* Command = T.MakeCommander(Me);

	AHeroUnit* Soldier = Army->SpawnUnitFor(Me, AHeroUnit::StaticClass(), FTransform(FVector(0.f, 500.f, 100.f)));
	AHeroUnit* Soldier2 = Army->SpawnUnitFor(Me, AHeroUnit::StaticClass(), FTransform(FVector(300.f, 500.f, 100.f)));
	AHeroUnit* Enemy = Army->SpawnUnitFor(Rival, AHeroUnit::StaticClass(), FTransform(FVector(600.f, 500.f, 100.f)));
	AHeroWorker* Worker = T.SpawnWorker(Me, FVector(0.f, -500.f, 100.f));
	AHeroWorker* Busy = T.SpawnWorker(Me, FVector(300.f, -500.f, 100.f));
	AHeroWorker* TheirWorker = T.SpawnWorker(Rival, FVector(600.f, -500.f, 100.f));
	if (!TestNotNull(TEXT("Everything spawned"), Soldier) || !Soldier2 || !Enemy || !Worker || !Busy || !TheirWorker)
	{
		return false;
	}

	// Clicks.
	TestTrue(TEXT("Clicking own worker selects it"), Command->HandleSelectClick(HeroRTSCommandSelectionTest::HitOn(Worker), false));
	TestEqual(TEXT("One worker selected"), Command->GetSelectedWorkers().Num(), 1);
	TestTrue(TEXT("Shift-click a soldier adds it"), Command->HandleSelectClick(HeroRTSCommandSelectionTest::HitOn(Soldier), true));
	TestEqual(TEXT("Mixed selection keeps the worker"), Command->GetSelectedWorkers().Num(), 1);
	TestEqual(TEXT("...and has the soldier"), Command->GetSelectedUnits().Num(), 1);
	Command->HandleSelectClick(HeroRTSCommandSelectionTest::HitOn(Worker), true);
	TestEqual(TEXT("Shift-click a selected worker removes it"), Command->GetSelectedWorkers().Num(), 0);
	TestFalse(TEXT("Enemy worker can't be selected"), Command->HandleSelectClick(HeroRTSCommandSelectionTest::HitOn(TheirWorker), false));
	TestTrue(TEXT("Plain click on nothing of mine clears"), Command->IsSelectionEmpty());

	// Hotkeys.
	TestEqual(TEXT("Select army takes both own soldiers"), Command->SelectWholeArmy(), 2);
	TestEqual(TEXT("...and no workers"), Command->GetSelectedWorkers().Num(), 0);
	Busy->OrderMoveTo(FVector(5000.f, 0.f, 0.f));
	Worker->OrderStop();
	TestEqual(TEXT("Select idle workers finds only the idle one"), Command->SelectIdleWorkers(), 1);
	TestTrue(TEXT("...which is Worker"), Command->GetSelectedWorkers().Num() == 1 && Command->GetSelectedWorkers()[0] == Worker);
	TestEqual(TEXT("...and replaces the army selection"), Command->GetSelectedUnits().Num(), 0);

	// Box rule: soldiers win over workers.
	TArray<AHeroWorker*> BoxWorkers = { Worker, Busy };
	UArmyCommandComponent::ApplyBoxPriority({ Soldier }, BoxWorkers);
	TestEqual(TEXT("A box with soldiers drops the workers"), BoxWorkers.Num(), 0);
	BoxWorkers = { Worker, Busy };
	UArmyCommandComponent::ApplyBoxPriority({}, BoxWorkers);
	TestEqual(TEXT("A box of only workers keeps them"), BoxWorkers.Num(), 2);

	// HUD line.
	TestEqual(TEXT("HUD selection text"), AResourceHUD::GetSelectionText(3, 1), FString(TEXT("Selected: 3 soldiers, 1 worker")));
	TestTrue(TEXT("HUD shows nothing for an empty selection"), AResourceHUD::GetSelectionText(0, 0).IsEmpty());

	Command->ClearSelection();
	TestTrue(TEXT("Clear empties both lists"), Command->IsSelectionEmpty());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
