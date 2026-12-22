#include "Misc/AutomationTest.h"
#include "Economy/HeroWorker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Player/HeroPlayerController.h"
#include "Units/ArmyCommandComponent.h"
#include "Units/ArmySubsystem.h"
#include "Units/HeroUnit.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSGamepadDeviceTest, "HeroRTS.Gamepad.DeviceSwitch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSGamepadDeviceTest::RunTest(const FString& Parameters)
{
	auto Classify = [](const FKey& Key, EInputEvent Event, float Amount) -> int32
	{
		const TOptional<bool> R = AHeroPlayerController::ClassifyInputDevice(Key, Event, Amount);
		return R.IsSet() ? (R.GetValue() ? 1 : 0) : -1;
	};
	TestEqual(TEXT("A button means pad"), Classify(EKeys::Gamepad_FaceButton_Bottom, IE_Pressed, 1.f), 1);
	TestEqual(TEXT("Stick pushed means pad"), Classify(EKeys::Gamepad_LeftX, IE_Axis, 0.8f), 1);
	TestEqual(TEXT("Stick drift says nothing"), Classify(EKeys::Gamepad_LeftX, IE_Axis, 0.1f), -1);
	TestEqual(TEXT("Trigger pulled means pad"), Classify(EKeys::Gamepad_RightTriggerAxis, IE_Axis, 0.9f), 1);
	TestEqual(TEXT("Releases say nothing"), Classify(EKeys::Gamepad_FaceButton_Bottom, IE_Released, 0.f), -1);
	TestEqual(TEXT("Key means keyboard"), Classify(EKeys::W, IE_Pressed, 1.f), 0);
	TestEqual(TEXT("Click means mouse"), Classify(EKeys::LeftMouseButton, IE_Pressed, 1.f), 0);
	TestEqual(TEXT("Mouse move means mouse"), Classify(EKeys::MouseX, IE_Axis, 14.f), 0);
	TestEqual(TEXT("Mouse jitter says nothing"), Classify(EKeys::MouseY, IE_Axis, 0.5f), -1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSGamepadPaintSelectTest, "HeroRTS.Gamepad.PaintSelect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSGamepadPaintSelectTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};
	auto Spawn = [World](UClass* Class, const FVector& At) -> AActor*
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		return World->SpawnActor<AActor>(Class, FTransform(At), Params);
	};
	AHeroRTSPlayerState* Me = Cast<AHeroRTSPlayerState>(Spawn(AHeroRTSPlayerState::StaticClass(), FVector::ZeroVector));
	AHeroRTSPlayerState* Rival = Cast<AHeroRTSPlayerState>(Spawn(AHeroRTSPlayerState::StaticClass(), FVector::ZeroVector));
	Me->SetTeamId(0);
	Me->SetHeroLevel(1);
	Rival->SetTeamId(1);
	Rival->SetHeroLevel(1);
	UArmySubsystem* Army = World->GetSubsystem<UArmySubsystem>();
	if (!TestNotNull(TEXT("Army subsystem"), Army))
	{
		return false;
	}
	AHeroUnit* Near = Army->SpawnUnitFor(Me, AHeroUnit::StaticClass(), FTransform(FVector(100.f, 0.f, 100.f)));
	AHeroUnit* Far = Army->SpawnUnitFor(Me, AHeroUnit::StaticClass(), FTransform(FVector(2000.f, 0.f, 100.f)));
	AHeroUnit* Enemy = Army->SpawnUnitFor(Rival, AHeroUnit::StaticClass(), FTransform(FVector(0.f, 150.f, 100.f)));
	AHeroWorker* Worker = Cast<AHeroWorker>(Spawn(AHeroWorker::StaticClass(), FVector(-150.f, 0.f, 100.f)));
	AHeroWorker* FarWorker = Cast<AHeroWorker>(Spawn(AHeroWorker::StaticClass(), FVector(-2500.f, 0.f, 100.f)));
	if (!TestNotNull(TEXT("Units spawned"), Near) || !Far || !Enemy || !Worker || !FarWorker)
	{
		return false;
	}
	Worker->SetOwningPlayer(Me);
	FarWorker->SetOwningPlayer(Me);

	APlayerController* PC = Cast<APlayerController>(Spawn(APlayerController::StaticClass(), FVector::ZeroVector));
	PC->PlayerState = Me;
	UArmyCommandComponent* Command = NewObject<UArmyCommandComponent>(PC);
	Command->RegisterComponent();

	// Reticle over the origin with a 300 cm brush: the near soldier and worker, never the enemy.
	TestEqual(TEXT("Paint picks up what is under the brush"), Command->AddNearGround(FVector::ZeroVector, 300.f), 2);
	TestEqual(TEXT("Painting the same spot adds nothing new"), Command->AddNearGround(FVector::ZeroVector, 300.f), 0);
	TestFalse(TEXT("Enemy never selected"), Command->GetSelectedUnits().Contains(Enemy));

	// Pan across to the far soldier while A is still held: it is added.
	TestEqual(TEXT("Panning adds more"), Command->AddNearGround(FVector(2000.f, 0.f, 0.f), 300.f), 1);
	TestEqual(TEXT("Two soldiers selected"), Command->GetSelectedUnits().Num(), 2);

	// Letting go of A: soldiers win over workers, as with the mouse box.
	Command->ApplyPriorityToSelection();
	TestEqual(TEXT("Workers dropped when soldiers are selected"), Command->GetSelectedWorkers().Num(), 0);
	TestEqual(TEXT("Soldiers kept"), Command->GetSelectedUnits().Num(), 2);

	// X aim assist: bare ground next to an enemy targets the enemy; own units never; too far, nothing.
	TestTrue(TEXT("Snap finds the enemy beside the reticle"),
		AHeroPlayerController::FindPadOrderSnap(World, 0, FVector(0.f, 300.f, 0.f), 250.f) == Enemy);
	TestNull(TEXT("No snap out of range"), AHeroPlayerController::FindPadOrderSnap(World, 0, FVector(0.f, 1200.f, 0.f), 250.f));
	TestNull(TEXT("Never snaps onto own soldiers"),
		AHeroPlayerController::FindPadOrderSnap(World, 0, FVector(100.f, 0.f, 0.f), 100.f));

		// A worker-only paint keeps the workers.
	Command->ClearSelection();
	Command->AddNearGround(FVector(-2500.f, 0.f, 0.f), 300.f);
	Command->ApplyPriorityToSelection();
	TestEqual(TEXT("Worker-only paint keeps the worker"), Command->GetSelectedWorkers().Num(), 1);
	return true;
}

#endif
