#include "Playtest/HeroPlaytestBot.h"

#include "Abilities/WarlordAbilities.h"
#include "Abilities/WarlordCombatLibrary.h"
#include "Abilities/WarlordCombatSettings.h"
#include "Buildings/BuildingPlacementComponent.h"
#include "Buildings/BuildingPlacementRules.h"
#include "Buildings/HeroBarracks.h"
#include "Buildings/HeroBuilding.h"
#include "Buildings/HeroTower.h"
#include "Buildings/HeroTownHall.h"
#include "Components/StaticMeshComponent.h"
#include "Economy/HeroWorker.h"
#include "Economy/ResourceNode.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/HeroRTSGameMode.h"
#include "Game/HeroRTSGameState.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Hero/HeroCharacter.h"
#include "HeroRTS.h"
#include "UnrealClient.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Player/HeroPlayerController.h"
#include "Progression/HeroProgressionComponent.h"
#include "Progression/HeroRTSProgressionSettings.h"
#include "Progression/ProgressionStandIns.h"
#include "Units/ArmyCommandComponent.h"
#include "Units/ArmySubsystem.h"
#include "Units/HeroUnit.h"
#include "UObject/ConstructorHelpers.h"

#if !UE_BUILD_SHIPPING

namespace
{
	const TCHAR* AgeName(EFactionAge Age)
	{
		return Age == EFactionAge::Age1 ? TEXT("Age1") : Age == EFactionAge::Age2 ? TEXT("Age2") : TEXT("Age3+");
	}

	FString Res(const FResourceAmount& R)
	{
		return FString::Printf(TEXT("wood=%d stone=%d"), R.Wood, R.Stone);
	}

	float Dist2D(const AActor* A, const AActor* B)
	{
		return (A && B) ? FVector::Dist2D(A->GetActorLocation(), B->GetActorLocation()) : MAX_flt;
	}

	/** Distance from the hero to the nearest point of Target's collision, like the swing trace sees it. */
	float EdgeDistance(const AActor* From, const AActor* Target)
	{
		if (!From || !Target)
		{
			return MAX_flt;
		}
		FVector Origin, Extent;
		Target->GetActorBounds(true, Origin, Extent);
		const FVector P = From->GetActorLocation();
		const FVector Closest(
			FMath::Clamp(P.X, Origin.X - Extent.X, Origin.X + Extent.X),
			FMath::Clamp(P.Y, Origin.Y - Extent.Y, Origin.Y + Extent.Y),
			P.Z);
		return FVector::Dist2D(P, Closest);
	}

	bool IsAlive(const AActor* Actor)
	{
		if (!IsValid(Actor))
		{
			return false;
		}
		if (const AProgressionStandIn* StandIn = Cast<AProgressionStandIn>(Actor))
		{
			return !StandIn->IsDead();
		}
		if (const AHeroBuilding* Building = Cast<AHeroBuilding>(Actor))
		{
			return !Building->IsDestroyed();
		}
		if (const AHeroUnit* Unit = Cast<AHeroUnit>(Actor))
		{
			return !Unit->IsDead();
		}
		if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(Actor))
		{
			return !Hero->IsDead();
		}
		return true;
	}

	float HealthOf(const AActor* Actor)
	{
		if (const AProgressionStandIn* StandIn = Cast<AProgressionStandIn>(Actor))
		{
			return StandIn->GetHealth();
		}
		if (const AHeroBuilding* Building = Cast<AHeroBuilding>(Actor))
		{
			return Building->GetHealth();
		}
		if (const AHeroUnit* Unit = Cast<AHeroUnit>(Actor))
		{
			return Unit->GetHealth();
		}
		if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(Actor))
		{
			return Hero->GetHealth();
		}
		return -1.f;
	}
}

AHeroPlaytestBot::AHeroPlaytestBot()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	SetActorTickEnabled(true);
}

void AHeroPlaytestBot::BeginPlay()
{
	Super::BeginPlay();
	StartTime = GetWorld()->GetTimeSeconds();
	FParse::Value(FCommandLine::Get(), TEXT("HeroPlaytestMaxSeconds="), MaxMatchSeconds);
	bShots = FParse::Param(FCommandLine::Get(), TEXT("HeroPlaytestShots"));
	FParse::Value(FCommandLine::Get(), TEXT("HeroPlaytestShotEvery="), ShotEvery);
	Event(TEXT("BotStarted"), FString::Printf(TEXT("max_seconds=%.0f"), MaxMatchSeconds));
}

float AHeroPlaytestBot::Now() const
{
	return GetWorld()->GetTimeSeconds() - StartTime;
}

void AHeroPlaytestBot::Event(const TCHAR* Name, const FString& Details)
{
	UE_LOG(LogHeroRTS, Display, TEXT("PLAYTEST|EVENT|%.1f|%s|%s"), Now(), Name, *Details);
	static const TSet<FString> ShotEvents = { TEXT("Built"), TEXT("UnitReady"), TEXT("RaidStart"), TEXT("RespawnTest"),
		TEXT("Age2"), TEXT("WarCry"), TEXT("EnemyTownHallRazed"), TEXT("MatchWon"), TEXT("ArmyOrder") };
	if (ShotEvents.Contains(Name))
	{
		TakeShot(Name);
	}
}

void AHeroPlaytestBot::TakeShot(const TCHAR* Label)
{
	// -HeroPlaytestShots: needs a real renderer (for example Vulkan on lavapipe with -RenderOffscreen).
	if (!bShots || FApp::CanEverRender() == false)
	{
		return;
	}
	const FString File = FString::Printf(TEXT("%s/HeroPlaytest/%04d_%s.png"), *FPaths::ScreenShotDir(), FMath::RoundToInt(Now()), Label);
	FScreenshotRequest::RequestScreenshot(File, /*bShowUI*/ true, /*bAddFilenameSuffix*/ false);
	UE_LOG(LogHeroRTS, Display, TEXT("PLAYTEST|SHOT|%.1f|%s"), Now(), *File);
	// Also an overview from a high camera, a couple of frames later (see TickOverviewShot).
	if (OverviewStep == 0)
	{
		OverviewStep = 1;
		OverviewLabel = FString(Label) + TEXT("_overview");
	}
}

void AHeroPlaytestBot::TickOverviewShot()
{
	if (!PC || OverviewStep == 0)
	{
		return;
	}
	if (OverviewStep == 1)
	{
		// Look at the action: the hero and whatever it is heading for, or the base early on.
		const AHeroCharacter* Hero = GetHero();
		FVector Focus = bTownHallPlaced && MyTownHall ? (MyTownHall->GetActorLocation() + StartLocation) * 0.5f : StartLocation;
		if (Hero && (bAssault || (bRaidSpawned && !bRaidOver)))
		{
			Focus = IsValid(HeroTarget) ? (Hero->GetActorLocation() + HeroTarget->GetActorLocation()) * 0.5f : Hero->GetActorLocation();
		}
		if (!OverviewCamera)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			OverviewCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params);
			if (OverviewCamera)
			{
				OverviewCamera->GetCameraComponent()->SetFieldOfView(70.f);
				OverviewCamera->GetCameraComponent()->bConstrainAspectRatio = false;
			}
		}
		if (!OverviewCamera)
		{
			OverviewStep = 0;
			return;
		}
		const FVector Eye = Focus + FVector(-2200.f, -2200.f, 2600.f);
		OverviewCamera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
		SavedViewTarget = PC->GetViewTarget();
		PC->SetViewTarget(OverviewCamera);
		OverviewStep = 2;
	}
	else if (OverviewStep == 2)
	{
		const FString File = FString::Printf(TEXT("%s/HeroPlaytest/%04d_%s.png"), *FPaths::ScreenShotDir(), FMath::RoundToInt(Now()), *OverviewLabel);
		FScreenshotRequest::RequestScreenshot(File, true, false);
		OverviewStep = 3;
	}
	else
	{
		PC->SetViewTarget(IsValid(SavedViewTarget) ? SavedViewTarget.Get() : PC->GetPawn());
		OverviewStep = 0;
	}
}

AHeroCharacter* AHeroPlaytestBot::GetHero() const
{
	return PC ? PC->GetPawn<AHeroCharacter>() : nullptr;
}

void AHeroPlaytestBot::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Step == EStep::Done)
	{
		return;
	}
	if (Step == EStep::Setup)
	{
		// Wait for the local player and hero to exist.
		PC = Cast<AHeroPlayerController>(GetWorld()->GetFirstPlayerController());
		if (!PC || !PC->GetPawn() || !PC->GetPlayerState<AHeroRTSPlayerState>())
		{
			if (Now() > 30.f)
			{
				Finish(TEXT("FAIL_NO_PLAYER"));
			}
			return;
		}
		SetupScenario();
		Step = EStep::Playing;
		return;
	}

	PumpKeys();
	DriveHero(DeltaSeconds);

	ThinkTimer -= DeltaSeconds;
	if (ThinkTimer <= 0.f)
	{
		ThinkTimer = 0.2f;
		Think();
	}
	SnapshotTimer -= DeltaSeconds;
	if (SnapshotTimer <= 0.f)
	{
		SnapshotTimer = 5.f;
		Snapshot();
	}
	TickOverviewShot();
	if (bShots && ShotEvery > 0.f && OverviewStep == 0)
	{
		ShotTimer -= DeltaSeconds;
		if (ShotTimer <= 0.f)
		{
			ShotTimer = ShotEvery;
			TakeShot(PC && PC->IsInCommandView() ? TEXT("command") : TEXT("hero"));
		}
	}
	if (Now() > MaxMatchSeconds && Step != EStep::Done)
	{
		Finish(TEXT("TIMEOUT"));
	}
}

// ---------------------------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------------------------

void AHeroPlaytestBot::SetupScenario()
{
	UWorld* World = GetWorld();
	PS = PC->GetPlayerState<AHeroRTSPlayerState>();
	Placement = PC->FindComponentByClass<UBuildingPlacementComponent>();
	StartLocation = PC->GetPawn()->GetActorLocation();

	Event(TEXT("Map"), FString::Printf(TEXT("map=%s hero_at=%s team=%d"), *World->GetMapName(),
		*StartLocation.ToCompactString(), PS->GetTeamId()));
	Event(TEXT("Start"), FString::Printf(TEXT("%s level=%d age=%s placement_component=%s"), *Res(PS->GetResources()),
		PS->GetHeroLevel(), AgeName(PS->GetFactionAge()), Placement ? TEXT("yes") : TEXT("MISSING")));

	for (TActorIterator<AProgressionStandIn> It(World); It; ++It)
	{
		if (It->IsA<AEnemyTownHallStandIn>()) { EnemyTownHall = *It; }
		if (It->IsA<AEnemyHeroStandIn>()) { EnemyHero = *It; }
		UE_LOG(LogHeroRTS, Display, TEXT("PLAYTEST|ENT|%s|%.0f|%.0f|%.0f|hp=%.0f"), *It->GetClass()->GetName(),
			It->GetActorLocation().X, It->GetActorLocation().Y, It->GetActorLocation().Z, It->GetHealth());
	}
	if (!EnemyTownHall || !EnemyHero)
	{
		Finish(TEXT("FAIL_NO_ENEMY"));
		return;
	}
	EnemyBase = EnemyTownHall->GetActorLocation();

	// What a player finds on the map today, before the bot adds anything.
	int32 Nodes = 0, Workers = 0;
	for (TActorIterator<AResourceNode> It(World); It; ++It) { ++Nodes; }
	for (TActorIterator<AHeroWorker> It(World); It; ++It) { ++Workers; }
	Event(TEXT("MapContents"), FString::Printf(TEXT("resource_nodes=%d workers=%d town_halls=%d"), Nodes, Workers, CountMine(AHeroTownHall::StaticClass())));

	EnsureGround();

	// SCAFFOLD: the player starts with nothing and the town hall costs wood and stone, so a
	// stockpile for it is granted. Without it the match cannot start.
	const FResourceAmount TownHallCost = AHeroBuilding::GetCostOf(AHeroTownHall::StaticClass());
	if (!PS->CanAfford(TownHallCost))
	{
		FResourceAmount Grant;
		Grant.Wood = FMath::Max(0, TownHallCost.Wood - PS->GetResources().Wood);
		Grant.Stone = FMath::Max(0, TownHallCost.Stone - PS->GetResources().Stone);
		PS->AddResources(Grant);
		Event(TEXT("SCAFFOLD"), FString::Printf(TEXT("granted %s to afford the town hall (player starts with none)"), *Res(Grant)));
	}
	SpawnResourceNodes();
}

void AHeroPlaytestBot::EnsureGround()
{
	UWorld* World = GetWorld();
	// Check the ground between the start, the enemy base and the bot's base area.
	TArray<FVector> Probes = { StartLocation, EnemyBase, StartLocation + FVector(-1800, 0, 0),
		StartLocation + FVector(-1500, 1500, 0), StartLocation + FVector(-1500, -1500, 0), FMath::Lerp(StartLocation, EnemyBase, 0.5f) };
	int32 Missing = 0;
	for (const FVector& P : Probes)
	{
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 3000), P - FVector(0, 0, 5000), ECC_Visibility))
		{
			++Missing;
		}
	}
	Event(TEXT("GroundCheck"), FString::Printf(TEXT("probes=%d without_ground=%d"), Probes.Num(), Missing));
	if (Missing == 0)
	{
		return;
	}

	// SCAFFOLD: the template map's floor is too small for a base and an enemy base, so lay a
	// large flat floor just under the existing one.
	FHitResult Hit;
	float FloorZ = StartLocation.Z - 100.f;
	if (World->LineTraceSingleByChannel(Hit, StartLocation, StartLocation - FVector(0, 0, 5000), ECC_Visibility))
	{
		FloorZ = Hit.ImpactPoint.Z;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Center = FMath::Lerp(StartLocation, EnemyBase, 0.5f);
	AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(Center.X, Center.Y, FloorZ - 50.f - 1.f), FRotator::ZeroRotator, Params);
	if (Floor && Cube)
	{
		Floor->SetMobility(EComponentMobility::Movable);
		Floor->GetStaticMeshComponent()->SetStaticMesh(Cube);
		Floor->SetActorScale3D(FVector(150.f, 150.f, 1.f)); // 15,000 x 15,000 cm, 1 m thick
		Floor->GetStaticMeshComponent()->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Event(TEXT("SCAFFOLD"), FString::Printf(TEXT("added a 150x150 m floor at z=%.0f (map floor too small)"), FloorZ));
	}
}

void AHeroPlaytestBot::SpawnResourceNodes()
{
	UWorld* World = GetWorld();
	// SCAFFOLD: the map has no resource nodes. Wood behind the base, stone to the sides.
	const FVector Base = StartLocation + FVector(-1400.f, 0.f, 0.f);
	struct FSpot { FVector Offset; EHeroResource Type; };
	const TArray<FSpot> Spots = {
		{ FVector(-900, -600, 0), EHeroResource::Wood }, { FVector(-900, -200, 0), EHeroResource::Wood },
		{ FVector(-900, 200, 0), EHeroResource::Wood }, { FVector(-900, 600, 0), EHeroResource::Wood },
		{ FVector(-1200, 0, 0), EHeroResource::Wood },
		{ FVector(0, -1300, 0), EHeroResource::Stone }, { FVector(400, -1300, 0), EHeroResource::Stone },
		{ FVector(0, 1300, 0), EHeroResource::Stone }, { FVector(400, 1300, 0), EHeroResource::Stone },
	};
	int32 Wood = 0, Stone = 0;
	for (const FSpot& Spot : Spots)
	{
		FVector At = Base + Spot.Offset;
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 3000), At - FVector(0, 0, 5000), ECC_Visibility))
		{
			At.Z = Hit.ImpactPoint.Z + 50.f;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AResourceNode* Node = World->SpawnActorDeferred<AResourceNode>(AResourceNode::StaticClass(), FTransform(At), nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Node)
		{
			Node->SetResourceType(Spot.Type);
			UGameplayStatics::FinishSpawningActor(Node, FTransform(At));
			(Spot.Type == EHeroResource::Wood ? Wood : Stone) += Node->GetRemaining();
			UE_LOG(LogHeroRTS, Display, TEXT("PLAYTEST|ENT|ResourceNode_%s|%.0f|%.0f|%.0f|amount=%d"),
				Spot.Type == EHeroResource::Wood ? TEXT("Wood") : TEXT("Stone"), At.X, At.Y, At.Z, Node->GetRemaining());
		}
	}
	Event(TEXT("SCAFFOLD"), FString::Printf(TEXT("spawned resource nodes holding wood=%d stone=%d (map has none)"), Wood, Stone));
}

void AHeroPlaytestBot::SpawnWorkers(int32 Count)
{
	UWorld* World = GetWorld();
	if (!MyTownHall)
	{
		return;
	}
	// SCAFFOLD: nothing trains workers yet, so the bot hands the player a starting crew.
	TArray<AResourceNode*> Wood, Stone;
	for (TActorIterator<AResourceNode> It(World); It; ++It)
	{
		(It->GetResourceType() == EHeroResource::Wood ? Wood : Stone).Add(*It);
	}
	const FVector Back = (StartLocation - EnemyBase).GetSafeNormal2D();
	for (int32 i = 0; i < Count; ++i)
	{
		const FVector At = MyTownHall->GetActorLocation() + Back * 800.f + FVector(0, (i - Count / 2) * 150.f, 50.f);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		AHeroWorker* Worker = World->SpawnActor<AHeroWorker>(AHeroWorker::StaticClass(), At, FRotator::ZeroRotator, Params);
		if (!Worker)
		{
			Event(TEXT("BUG"), TEXT("worker failed to spawn"));
			continue;
		}
		Worker->SetOwningPlayer(PS);
		// SCAFFOLD: workers cannot be selected in command view yet, so the split is set directly.
		// Three on wood, the rest on stone.
		TArray<AResourceNode*>& Pool = i < 3 ? Wood : Stone;
		if (Pool.Num() > 0)
		{
			Worker->OrderGather(Pool[i % Pool.Num()]);
		}
	}
	Event(TEXT("SCAFFOLD"), FString::Printf(TEXT("spawned %d workers (3 wood, %d stone); nothing trains workers yet"), Count, Count - 3));
}

// ---------------------------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------------------------

void AHeroPlaytestBot::PressKey(const FKey& Key)
{
	QueuedKeys.Add(Key);
}

void AHeroPlaytestBot::PumpKeys()
{
	if (!PC)
	{
		return;
	}
	// Release what was pressed last frame, then press what is queued. One key per frame keeps
	// Enhanced Input's triggers simple (pressed this frame, released the next).
	for (const FKey& Key : HeldKeys)
	{
		FInputKeyEventArgs Args = FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f);
		PC->InputKey(Args);
	}
	HeldKeys.Reset();
	if (QueuedKeys.Num() > 0)
	{
		const FKey Key = QueuedKeys[0];
		QueuedKeys.RemoveAt(0);
		FInputKeyEventArgs Args = FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f);
		PC->InputKey(Args);
		HeldKeys.Add(Key);
	}
}

// ---------------------------------------------------------------------------------------------
// Thinking
// ---------------------------------------------------------------------------------------------

void AHeroPlaytestBot::Think()
{
	if (!PC || !PS)
	{
		return;
	}
	CheckWin();
	if (Step == EStep::Done)
	{
		return;
	}

	// Level ups.
	if (PS->GetHeroLevel() != LastLevel)
	{
		LastLevel = PS->GetHeroLevel();
		const UHeroProgressionComponent* Progression = UHeroProgressionComponent::Find(PS);
		UArmySubsystem* Army = GetWorld()->GetSubsystem<UArmySubsystem>();
		Event(TEXT("HeroLevelUp"), FString::Printf(TEXT("level=%d xp=%d army_cap=%d"), LastLevel,
			Progression ? Progression->GetXP() : -1, Army ? Army->GetArmyCap(PS) : -1));
		Milestones.Add(*FString::Printf(TEXT("Level%d"), LastLevel), Now());
	}

	ThinkCommandView();
	ThinkEconomy();
	ThinkTests();
	ThinkHeroGoal();
}

bool AHeroPlaytestBot::WantsCommandView() const
{
	if (!PS)
	{
		return false;
	}
	if (!bTownHallPlaced || PendingArmyGoal)
	{
		return true;
	}
	if (!bBarracksPlaced && PS->CanAfford(AHeroBuilding::GetCostOf(AHeroBarracks::StaticClass())))
	{
		return true;
	}
	if (bBarracksPlaced && !bTowerPlaced && PS->CanAfford(AHeroBuilding::GetCostOf(AHeroTower::StaticClass())))
	{
		return true;
	}
	if (MyBarracks && !MyBarracks->IsDestroyed() && MyBarracks->GetQueueLength() == 0)
	{
		UArmySubsystem* Army = GetWorld()->GetSubsystem<UArmySubsystem>();
		// Keep a little back for Age 2 once the barracks and tower are up.
		if (Army && Army->CanAddUnit(PS) && PS->CanAfford(FResourceAmount{ 50, 20 }))
		{
			return true;
		}
	}
	return false;
}

void AHeroPlaytestBot::ThinkCommandView()
{
	const bool bWant = WantsCommandView();
	const bool bIn = PC->IsInCommandView();

	// A Tab press is in flight: see whether it did anything.
	if (TabPressedAt >= 0.f && Now() - TabPressedAt > 0.5f)
	{
		const bool bChanged = bIn == bTabWanted;
		if (!bTabChecked)
		{
			bTabChecked = true;
			bTabKeyWorks = bChanged;
			Event(TEXT("InputCheck"), FString::Printf(TEXT("Tab toggles view: %s"), bChanged ? TEXT("yes") : TEXT("NO")));
		}
		TabPressedAt = -1.f;
	}
	if (TabPressedAt >= 0.f)
	{
		return;
	}
	if (bWant != bIn)
	{
		// Leave command view only after a short stay, like a player would.
		if (bIn && CommandViewSince >= 0.f && Now() - CommandViewSince < 1.0f)
		{
			return;
		}
		bTabWanted = bWant;
		TabPressedAt = Now();
		++TabRequests;
		PressKey(EKeys::Tab);
	}
	if (bIn && CommandViewSince < 0.f)
	{
		CommandViewSince = Now();
	}
	if (!bIn)
	{
		CommandViewSince = -1.f;
	}
}

bool AHeroPlaytestBot::TryPlace(int32 Index, const TCHAR* Name, const FVector& Preferred)
{
	if (!Placement || !PC->IsInCommandView())
	{
		return false;
	}
	// Spiral out from the preferred spot until the rules accept one, like a player nudging the ghost.
	EBuildingPlaceResult Last = EBuildingPlaceResult::NotAllowed;
	TMap<EBuildingPlaceResult, int32> Refusals;
	for (int32 Ring = 0; Ring < 8; ++Ring)
	{
		const int32 Steps = Ring == 0 ? 1 : Ring * 8;
		for (int32 s = 0; s < Steps; ++s)
		{
			const float Angle = (2.f * PI * s) / Steps;
			const FVector At = Preferred + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Ring * 300.f;
			EBuildingPlaceResult Result = EBuildingPlaceResult::NotAllowed;
			AHeroBuilding* Built = Placement->PlaceOnServer(Index, At, 0.f, Result);
			if (Built && Result == EBuildingPlaceResult::Ok)
			{
				FString Refused;
				for (const TPair<EBuildingPlaceResult, int32>& R : Refusals)
				{
					Refused += FString::Printf(TEXT("%s x%d "), HeroBuildingPlacement::ResultToString(R.Key), R.Value);
				}
				Event(TEXT("Built"), FString::Printf(TEXT("%s at %s hp=%.0f after %s| now %s"), Name,
					*Built->GetActorLocation().ToCompactString(), Built->GetMaxHealth(), Refused.IsEmpty() ? TEXT("first try ") : *Refused,
					*Res(PS->GetResources())));
				UE_LOG(LogHeroRTS, Display, TEXT("PLAYTEST|ENT|%s|%.0f|%.0f|%.0f|mine"), Name,
					Built->GetActorLocation().X, Built->GetActorLocation().Y, Built->GetActorLocation().Z);
				Milestones.Add(Name, Now());
				if (AHeroTownHall* TH = Cast<AHeroTownHall>(Built)) { MyTownHall = TH; }
				if (AHeroBarracks* B = Cast<AHeroBarracks>(Built)) { MyBarracks = B; }
				return true;
			}
			Refusals.FindOrAdd(Result)++;
			Last = Result;
			if (Result == EBuildingPlaceResult::CannotAfford || Result == EBuildingPlaceResult::NeedsTownHall
				|| Result == EBuildingPlaceResult::TownHallLimit || Result == EBuildingPlaceResult::InvalidClass)
			{
				Event(TEXT("PlaceRefused"), FString::Printf(TEXT("%s: %s"), Name, HeroBuildingPlacement::ResultToString(Result)));
				return false;
			}
		}
	}
	Event(TEXT("BUG"), FString::Printf(TEXT("could not place %s anywhere near %s, last refusal %s"), Name,
		*Preferred.ToCompactString(), HeroBuildingPlacement::ResultToString(Last)));
	return false;
}

void AHeroPlaytestBot::ThinkEconomy()
{
	UWorld* World = GetWorld();
	const FVector Back = (StartLocation - EnemyBase).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(Back, FVector::UpVector);

	if (PC->IsInCommandView())
	{
		if (!bTownHallPlaced)
		{
			bTownHallPlaced = TryPlace(0, TEXT("TownHall"), StartLocation + Back * 900.f);
			if (bTownHallPlaced)
			{
				SpawnWorkers(5);
			}
			else
			{
				Event(TEXT("BUG"), TEXT("town hall could not be placed; giving up"));
				Finish(TEXT("FAIL_NO_TOWN_HALL"));
				return;
			}
		}
		else if (!bBarracksPlaced && PS->CanAfford(AHeroBuilding::GetCostOf(AHeroBarracks::StaticClass())))
		{
			bBarracksPlaced = TryPlace(1, TEXT("Barracks"), StartLocation + Side * 900.f + Back * 300.f);
		}
		else if (bBarracksPlaced && !bTowerPlaced && PS->CanAfford(AHeroBuilding::GetCostOf(AHeroTower::StaticClass())))
		{
			bTowerPlaced = TryPlace(2, TEXT("Tower"), StartLocation - Side * 700.f - Back * 300.f);
		}

		// Train with the T key while the barracks is idle and the army has room.
		if (MyBarracks && !MyBarracks->IsDestroyed() && MyBarracks->GetQueueLength() == 0 && QueuedKeys.Num() == 0)
		{
			UArmySubsystem* Army = World->GetSubsystem<UArmySubsystem>();
			if (Army && Army->CanAddUnit(PS) && PS->CanAfford(FResourceAmount{ 50, 20 }))
			{
				++TrainPresses;
				PressKey(EKeys::T);
			}
		}
	}

	// Count trained units as they appear.
	if (UArmySubsystem* Army = World->GetSubsystem<UArmySubsystem>())
	{
		const int32 Size = Army->GetArmySize(PS);
		if (Size > UnitsTrained)
		{
			UnitsTrained = Size;
			Event(TEXT("UnitReady"), FString::Printf(TEXT("army=%d/%d presses_of_T=%d %s"), Size, Army->GetArmyCap(PS), TrainPresses, *Res(PS->GetResources())));
			if (!Milestones.Contains(TEXT("FirstUnit")))
			{
				Milestones.Add(TEXT("FirstUnit"), Now());
			}
		}
		else if (Size < UnitsTrained)
		{
			UnitsTrained = Size;
		}
	}

	// Age 2. There is no key or button for it yet, so the bot calls the server request a UI
	// button would call (SCAFFOLD), as soon as the barracks and tower are up and it can afford it.
	if (!bAgeBought && bBarracksPlaced && bTowerPlaced)
	{
		UHeroProgressionComponent* Progression = UHeroProgressionComponent::Find(PS);
		if (Progression && Progression->CanAdvanceAge())
		{
			const FResourceAmount Before = PS->GetResources();
			Progression->ServerRequestAdvanceAge();
			if (PS->GetFactionAge() == EFactionAge::Age2)
			{
				bAgeBought = true;
				Milestones.Add(TEXT("Age2"), Now());
				const AHeroCharacter* Hero = GetHero();
				Event(TEXT("Age2"), FString::Printf(TEXT("bought (no key or button exists; called ServerRequestAdvanceAge) %s -> %s weapon_age=%s level=%d"),
					*Res(Before), *Res(PS->GetResources()), Hero ? AgeName(Hero->GetWeaponAge()) : TEXT("?"), PS->GetHeroLevel()));
			}
		}
	}
}

void AHeroPlaytestBot::ThinkTests()
{
	UWorld* World = GetWorld();
	AHeroRTSGameMode* GM = World->GetAuthGameMode<AHeroRTSGameMode>();
	UArmySubsystem* Army = World->GetSubsystem<UArmySubsystem>();

	// 1. A small enemy raid on the base once the tower stands and two units are trained:
	//    does the tower shoot, does the army fight back on its own, does XP come in?
	if (!bRaidSpawned && bTowerPlaced && Army && Army->GetArmySize(PS) >= 2)
	{
		bRaidSpawned = true;
		AHeroTower* Tower = nullptr;
		for (TActorIterator<AHeroTower> It(World); It; ++It) { Tower = *It; }
		const FVector Toward = (EnemyBase - StartLocation).GetSafeNormal2D();
		const FVector At = (Tower ? Tower->GetActorLocation() : StartLocation) + Toward * 1100.f + FVector(0, 0, 100);
		for (int32 i = 0; i < 3; ++i)
		{
			AHeroUnit* Unit = Army->SpawnUnitForTeam(1, AHeroUnit::StaticClass(), FTransform(At + FVector(0, i * 150.f, 0)));
			if (Unit)
			{
				Raiders.Add(Unit);
				// Raiders walk into the base and stand there, so they pick their own fights
				// (idle units hit back at whoever damages them).
				Unit->OrderMove(StartLocation + FVector(0, -200.f + i * 150.f, 0));
			}
		}
		Event(TEXT("RaidStart"), FString::Printf(TEXT("SCAFFOLD: %d enemy units sent at the tower from %s"), Raiders.Num(), *At.ToCompactString()));
	}
	if (bRaidSpawned && !bRaidOver)
	{
		// Report each raider's target whenever it changes.
		for (int32 i = 0; i < Raiders.Num(); ++i)
		{
			const AHeroUnit* Raider = Raiders[i];
			if (!IsAlive(Raider)) { continue; }
			const FHeroUnitOrder& Order = Raider->GetOrder();
			const FString Target = Order.Type == EHeroUnitOrderType::Attack ? GetNameSafe(Order.Target.Get())
				: Order.Type == EHeroUnitOrderType::Move ? TEXT("move") : TEXT("idle");
			FString& Last = RaiderTargets.FindOrAdd(i);
			if (Last != Target)
			{
				Last = Target;
				Event(TEXT("RaiderTarget"), FString::Printf(TEXT("raider %d -> %s (hp %.0f)"), i, *Target, Raider->GetHealth()));
			}
		}
		int32 Alive = 0;
		for (const AHeroUnit* Raider : Raiders) { Alive += IsAlive(Raider) ? 1 : 0; }
		if (Alive == 0)
		{
			bRaidOver = true;
			Milestones.Add(TEXT("RaidRepelled"), Now());
			float TowerHp = -1.f;
			for (TActorIterator<AHeroTower> It(World); It; ++It) { TowerHp = It->GetHealth(); }
			Event(TEXT("RaidOver"), FString::Printf(TEXT("all raiders dead after %.1fs, my army now %d, tower hp %.0f, hero xp %d"),
				Now() - Milestones.FindRef(TEXT("Tower")), Army ? Army->GetArmySize(PS) : -1, TowerHp,
				UHeroProgressionComponent::Find(PS) ? UHeroProgressionComponent::Find(PS)->GetXP() : -1));
		}
		else if (Now() - Milestones.FindRef(TEXT("Tower")) > 240.f)
		{
			bRaidOver = true;
			Event(TEXT("BUG"), FString::Printf(TEXT("%d raiders still alive after 4 minutes"), Alive));
		}
	}

	// 0. Does left click in command view also swing the hero's sword (both contexts are active)?
	if (!bClickCheckDone && bTownHallPlaced && PC->IsInCommandView() && GetHero() && QueuedKeys.Num() == 0)
	{
		if (ClickCheckAt < 0.f)
		{
			ClickCheckAt = Now();
			ClickCheckCombo = GetHero()->GetNextComboIndex();
			PressKey(EKeys::LeftMouseButton);
		}
		else if (Now() - ClickCheckAt > 0.3f)
		{
			bClickCheckDone = true;
			const int32 After = GetHero()->GetNextComboIndex();
			Event(TEXT("InputCheck"), FString::Printf(TEXT("left click in command view swings the hero: %s (combo %d -> %d)"),
				After != ClickCheckCombo ? TEXT("YES") : TEXT("no"), ClickCheckCombo, After));
		}
	}

	// War Cry and Shield Bash: did the key presses do anything?
	if (WarCryPressedAt >= 0.f && Now() - WarCryPressedAt > 0.5f)
	{
		int32 Buffed = 0, Total = 0;
		if (Army)
		{
			for (AHeroUnit* Unit : Army->GetUnitsOf(PS))
			{
				++Total;
				Buffed += UWarlordCombatLibrary::GetOutgoingDamageMultiplier(Unit) > 1.01f ? 1 : 0;
			}
		}
		Event(TEXT("WarCryCheck"), FString::Printf(TEXT("%d of %d units buffed, hero multiplier %.2f"), Buffed, Total,
			GetHero() ? UWarlordCombatLibrary::GetOutgoingDamageMultiplier(GetHero()) : -1.f));
		WarCryPressedAt = -1.f;
	}
	if (BashPressedAt >= 0.f && EnemyHero && Now() - BashPressedAt > 0.15f)
	{
		if (UWarlordCombatLibrary::IsStunned(EnemyHero) && !bBashSeen)
		{
			bBashSeen = true;
			Event(TEXT("ShieldBashCheck"), TEXT("Q stunned the enemy hero"));
		}
		BashPressedAt = -1.f;
	}

	// 2. Hero death and respawn at the town hall, once the raid is dealt with.
	if (!bRespawnTestStarted && bRaidOver && MyTownHall && GetHero())
	{
		bRespawnTestStarted = true;
		RespawnTestDiedAt = Now();
		AHeroCharacter* Hero = GetHero();
		Event(TEXT("RespawnTest"), TEXT("SCAFFOLD: killing my own hero to check the respawn"));
		UGameplayStatics::ApplyDamage(Hero, 100000.f, nullptr, this, UDamageType::StaticClass());
		Event(TEXT("RespawnTest"), FString::Printf(TEXT("hero dead=%s pawn_now=%s can_respawn=%s"),
			Hero->IsDead() ? TEXT("yes") : TEXT("NO"), PC->GetPawn() ? TEXT("still possessed") : TEXT("none"),
			GM && GM->CanTeamRespawnHero(PS->GetTeamId()) ? TEXT("yes") : TEXT("no")));
	}
	if (bRespawnTestStarted && !bRespawnTestDone)
	{
		AHeroCharacter* Hero = GetHero();
		if (Hero && !Hero->IsDead() && Now() - RespawnTestDiedAt > 0.5f)
		{
			bRespawnTestDone = true;
			Event(TEXT("RespawnTest"), FString::Printf(TEXT("respawned after %.1fs, %.0f cm from my town hall, hp=%.0f/%.0f weapon_age=%s"),
				Now() - RespawnTestDiedAt, Dist2D(Hero, MyTownHall), Hero->GetHealth(), Hero->GetMaxHealth(), AgeName(Hero->GetWeaponAge())));
		}
		else if (Now() - RespawnTestDiedAt > 30.f)
		{
			bRespawnTestDone = true;
			Event(TEXT("BUG"), TEXT("hero did not respawn within 30 s"));
		}
	}
}

AProgressionStandIn* AHeroPlaytestBot::FindNearestAliveDummy() const
{
	AProgressionStandIn* Best = nullptr;
	float BestDist = MAX_flt;
	const AHeroCharacter* Hero = GetHero();
	for (TActorIterator<ATargetDummy> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead())
		{
			const float D = Dist2D(Hero, *It);
			if (D < BestDist) { BestDist = D; Best = *It; }
		}
	}
	return Best;
}

void AHeroPlaytestBot::ThinkHeroGoal()
{
	UWorld* World = GetWorld();
	UArmySubsystem* Army = World->GetSubsystem<UArmySubsystem>();
	AHeroCharacter* Hero = GetHero();

	// Start the assault once Age 2 is bought and the army is at its cap (or time is running on).
	if (!bAssault && bAgeBought && bRespawnTestDone && Army
		&& (Army->GetArmySize(PS) >= Army->GetArmyCap(PS) || Now() > MaxMatchSeconds * 0.6f))
	{
		bAssault = true;
		AssaultStartTime = Now();
		EnemyTownHallHealthAtAssault = EnemyTownHall->GetHealth();
		Milestones.Add(TEXT("AssaultStart"), Now());
		Event(TEXT("AssaultStart"), FString::Printf(TEXT("army=%d/%d level=%d age=%s enemy_th_hp=%.0f"), Army->GetArmySize(PS),
			Army->GetArmyCap(PS), PS->GetHeroLevel(), AgeName(PS->GetFactionAge()), EnemyTownHall->GetHealth()));
	}

	AActor* Goal = nullptr;
	if (bAssault)
	{
		Goal = IsAlive(EnemyTownHall) ? static_cast<AActor*>(EnemyTownHall) : static_cast<AActor*>(EnemyHero);
	}
	else
	{
		// Train on the dummies for XP until the assault.
		Goal = FindNearestAliveDummy();
	}

	// Order the army at the goal: select every unit and right-click the target, as in command view
	// (the server ignores orders from third-person view, so switch first).
	if (bAssault && Goal != HeroTarget)
	{
		PendingArmyGoal = Goal;
	}
	if (bAssault && Army && PendingArmyGoal && PendingArmyGoal == Goal && PC->IsInCommandView() && PC->GetArmyCommand())
	{
		PendingArmyGoal = nullptr;
		TArray<AHeroUnit*> Units = Army->GetUnitsOf(PS);
		PC->GetArmyCommand()->SelectUnits(Units, false);
		FHitResult Hit;
		Hit.HitObjectHandle = FActorInstanceHandle(Goal);
		Hit.Location = Hit.ImpactPoint = Goal->GetActorLocation();
		Hit.bBlockingHit = true;
		const bool bSent = PC->GetArmyCommand()->HandleOrderClick(Hit);
		int32 Attacking = 0;
		for (const AHeroUnit* Unit : Units)
		{
			Attacking += (Unit->GetOrder().Type == EHeroUnitOrderType::Attack && Unit->GetOrder().Target.Get() == Goal) ? 1 : 0;
		}
		Event(TEXT("ArmyOrder"), FString::Printf(TEXT("attack %s with %d units: %s, %d now attacking it"), *Goal->GetClass()->GetName(),
			Units.Num(), bSent ? TEXT("sent") : TEXT("NOT SENT"), Attacking));
	}
	HeroTarget = Goal;

	// War Cry when the army is close, during the assault.
	int32 UnitsNearHero = 0;
	if (Army && Hero)
	{
		for (const AHeroUnit* Unit : Army->GetUnitsOf(PS)) { UnitsNearHero += Dist2D(Unit, Hero) < 1000.f ? 1 : 0; }
	}
	if (bAssault && Hero && bAgeBought && Goal && Dist2D(Hero, Goal) < 1500.f && UnitsNearHero >= 3)
	{
		const bool bReady = !UWarlordCombatLibrary::IsStunned(Hero);
		if (bReady && (!bWarCryUsed || FMath::Fmod(Now(), 31.f) < 0.2f))
		{
			const float Before = UWarlordCombatLibrary::GetOutgoingDamageMultiplier(Hero);
			PressKey(EKeys::F);
			if (!bWarCryUsed)
			{
				bWarCryUsed = true;
				WarCryPressedAt = Now();
				Event(TEXT("WarCry"), FString::Printf(TEXT("pressed F, hero multiplier before=%.2f"), Before));
			}
		}
	}
}

void AHeroPlaytestBot::DriveHero(float DeltaSeconds)
{
	AHeroCharacter* Hero = GetHero();
	if (!Hero || Hero->IsDead() || !IsValid(HeroTarget) || PC->IsInCommandView())
	{
		return;
	}
	const FVector ToTarget = (HeroTarget->GetActorLocation() - Hero->GetActorLocation()).GetSafeNormal2D();
	const FRotator Face = ToTarget.Rotation();
	PC->SetControlRotation(FRotator(0.f, Face.Yaw, 0.f));
	Hero->SetActorRotation(FRotator(0.f, Face.Yaw, 0.f));

	const float Range = Hero->GetCurrentWeaponStats().Range;
	const float Edge = EdgeDistance(Hero, HeroTarget);
	if (Edge > Range * 0.6f)
	{
		Hero->AddMovementInput(ToTarget, 1.f);
		// Stuck check.
		StuckTimer += DeltaSeconds;
		if (StuckTimer > 4.f)
		{
			if (FVector::Dist2D(LastHeroLocation, Hero->GetActorLocation()) < 100.f && StuckReports < 5)
			{
				++StuckReports;
				Event(TEXT("BUG"), FString::Printf(TEXT("hero stuck at %s trying to reach %s"), *Hero->GetActorLocation().ToCompactString(), *HeroTarget->GetName()));
			}
			StuckTimer = 0.f;
			LastHeroLocation = Hero->GetActorLocation();
		}
		return;
	}
	StuckTimer = 0.f;
	LastHeroLocation = Hero->GetActorLocation();

	// In reach: swing with left click whenever the combo allows another swing.
	if (Hero->CanStartSwing() && QueuedKeys.Num() == 0 && Now() - LastSwingKeyTime > 0.1f)
	{
		LastSwingKeyTime = Now();
		++SwingsPressed;
		// Shield Bash on the enemy hero when it is off cooldown (Q).
		if (HeroTarget == EnemyHero && SwingsPressed % 6 == 0)
		{
			PressKey(EKeys::Q);
			BashPressedAt = Now();
			++BashPresses;
		}
		PressKey(EKeys::LeftMouseButton);
	}
}

// ---------------------------------------------------------------------------------------------
// Reporting
// ---------------------------------------------------------------------------------------------

int32 AHeroPlaytestBot::CountMine(UClass* Class) const
{
	int32 Count = 0;
	for (TActorIterator<AHeroBuilding> It(GetWorld()); It; ++It)
	{
		if (It->IsA(Class) && !It->IsDestroyed() && PS && It->GetOwningPlayer() == PS)
		{
			++Count;
		}
	}
	return Count;
}

void AHeroPlaytestBot::Snapshot()
{
	if (!PS)
	{
		return;
	}
	UArmySubsystem* Army = GetWorld()->GetSubsystem<UArmySubsystem>();
	const UHeroProgressionComponent* Progression = UHeroProgressionComponent::Find(PS);
	const AHeroCharacter* Hero = GetHero();
	int32 Idle = 0, Moving = 0, Gathering = 0, Returning = 0;
	FString WorkerPos;
	for (TActorIterator<AHeroWorker> It(GetWorld()); It; ++It)
	{
		switch (It->GetWorkerState())
		{
		case EWorkerState::Idle: ++Idle; break;
		case EWorkerState::MovingToNode: ++Moving; break;
		case EWorkerState::Gathering: ++Gathering; break;
		case EWorkerState::Returning: ++Returning; break;
		}
		WorkerPos += FString::Printf(TEXT("%.0f:%.0f;"), It->GetActorLocation().X, It->GetActorLocation().Y);
	}
	FString UnitPos;
	for (TActorIterator<AHeroUnit> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead())
		{
			UnitPos += FString::Printf(TEXT("%d:%.0f:%.0f;"), It->GetTeamId(), It->GetActorLocation().X, It->GetActorLocation().Y);
		}
	}
	int32 NodeLeft = 0;
	for (TActorIterator<AResourceNode> It(GetWorld()); It; ++It) { NodeLeft += It->GetRemaining(); }

	UE_LOG(LogHeroRTS, Display, TEXT("PLAYTEST|SNAP|%.1f|wood=%d|stone=%d|xp=%d|level=%d|age=%d|army=%d|cap=%d|hero=%.0f:%.0f|hero_hp=%.0f|view=%s|workers=idle%d,move%d,gather%d,return%d|enemy_th=%.0f|enemy_hero=%.0f|nodes_left=%d|wpos=%s|upos=%s"),
		Now(), PS->GetResources().Wood, PS->GetResources().Stone, Progression ? Progression->GetXP() : -1, PS->GetHeroLevel(),
		(int32)PS->GetFactionAge(), Army ? Army->GetArmySize(PS) : -1, Army ? Army->GetArmyCap(PS) : -1,
		Hero ? Hero->GetActorLocation().X : 0.f, Hero ? Hero->GetActorLocation().Y : 0.f, Hero ? Hero->GetHealth() : 0.f,
		PC->IsInCommandView() ? TEXT("command") : TEXT("third"), Idle, Moving, Gathering, Returning,
		EnemyTownHall ? EnemyTownHall->GetHealth() : -1.f, EnemyHero ? EnemyHero->GetHealth() : -1.f, NodeLeft, *WorkerPos, *UnitPos);
}

void AHeroPlaytestBot::CheckWin()
{
	if (EnemyTownHall && !bTownHallRazed && EnemyTownHall->IsDead())
	{
		bTownHallRazed = true;
		Milestones.Add(TEXT("TownHallRazed"), Now());
		UArmySubsystem* Army = GetWorld()->GetSubsystem<UArmySubsystem>();
		Event(TEXT("EnemyTownHallRazed"), FString::Printf(TEXT("%.1fs after the assault began, army left=%d"),
			Now() - AssaultStartTime, Army ? Army->GetArmySize(PS) : -1));
	}
	const AHeroRTSGameState* GS = GetWorld()->GetGameState<AHeroRTSGameState>();
	if (GS && GS->IsMatchWon())
	{
		Milestones.Add(TEXT("Win"), Now());
		Event(TEXT("MatchWon"), FString::Printf(TEXT("winning_team=%d my_team=%d"), GS->GetWinningTeam(), PS->GetTeamId()));
		Finish(GS->GetWinningTeam() == PS->GetTeamId() ? TEXT("WIN") : TEXT("LOSS"));
	}
	else if (bTownHallRazed && EnemyHero && EnemyHero->IsDead() && !Milestones.Contains(TEXT("EnemyHeroDownNoWin")))
	{
		Milestones.Add(TEXT("EnemyHeroDownNoWin"), Now());
		Event(TEXT("BUG"), TEXT("enemy town hall razed and enemy hero dead, but no winner declared"));
	}
}

void AHeroPlaytestBot::Finish(const TCHAR* Result)
{
	if (Step == EStep::Done)
	{
		return;
	}
	Step = EStep::Done;
	FString Times;
	for (const TPair<FName, float>& M : Milestones)
	{
		Times += FString::Printf(TEXT("%s=%.0f "), *M.Key.ToString(), M.Value);
	}
	Snapshot();
	Event(TEXT("Stats"), FString::Printf(TEXT("swing_presses=%d train_presses=%d bash_presses=%d bash_stun_seen=%s tab_presses=%d tab_works=%s"), SwingsPressed, TrainPresses, BashPresses, bBashSeen ? TEXT("yes") : TEXT("no"), TabRequests, bTabKeyWorks ? TEXT("yes") : TEXT("no")));
	UE_LOG(LogHeroRTS, Display, TEXT("PLAYTEST|RESULT|%s|%.1f|%s"), Result, Now(), *Times);
	FPlatformMisc::RequestExit(false, TEXT("HeroPlaytest finished"));
}

// ---------------------------------------------------------------------------------------------
// Subsystem
// ---------------------------------------------------------------------------------------------

bool UHeroPlaytestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return FParse::Param(FCommandLine::Get(), TEXT("HeroPlaytest"));
}

void UHeroPlaytestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.IsGameWorld() && InWorld.GetNetMode() != NM_Client)
	{
		InWorld.SpawnActor<AHeroPlaytestBot>();
	}
}

#else

AHeroPlaytestBot::AHeroPlaytestBot() {}
void AHeroPlaytestBot::Tick(float DeltaSeconds) { Super::Tick(DeltaSeconds); }
void AHeroPlaytestBot::BeginPlay() { Super::BeginPlay(); }
bool UHeroPlaytestSubsystem::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UHeroPlaytestSubsystem::OnWorldBeginPlay(UWorld& InWorld) { Super::OnWorldBeginPlay(InWorld); }

#endif
