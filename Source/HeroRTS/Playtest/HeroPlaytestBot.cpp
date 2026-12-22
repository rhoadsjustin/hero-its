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
#include "Gear/GearCache.h"
#include "Gear/GearGuard.h"
#include "Gear/HeroGear.h"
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
#include "Progression/EnemyCommander.h"
#include "Progression/HeroRTSProgressionSettings.h"
#include "Progression/ProgressionStandIns.h"
#include "Units/ArmyCommandComponent.h"
#include "Player/CommandViewCamera.h"
#include "Units/ArmySubsystem.h"
#include "Units/HeroNavigation.h"
#include "Units/HeroUnit.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "UObject/ConstructorHelpers.h"

#if !UE_BUILD_SHIPPING

namespace
{
	const TCHAR* AgeName(EFactionAge Age)
	{
		return Age == EFactionAge::Age1 ? TEXT("Age1") : Age == EFactionAge::Age2 ? TEXT("Age2") : TEXT("Age3");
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
	// Keeps pressing keys while the game is paused, so it can resume it.
	PrimaryActorTick.bTickEvenWhenPaused = true;
	SetActorTickEnabled(true);
}

void AHeroPlaytestBot::TickPauseCheck()
{
	const bool bPaused = PC && PC->IsPaused();
	switch (PauseCheckStage)
	{
	case 0:
		if (Now() > 20.f && QueuedKeys.Num() == 0 && HeldKeys.Num() == 0)
		{
			PauseCheckStage = 1;
			PausedFrames = 0;
			PressKey(EKeys::P);
		}
		break;
	case 1:
		if (bPaused)
		{
			if (++PausedFrames >= 5)
			{
				PauseCheckStage = 2;
				PressKey(EKeys::P);
			}
		}
		else if (++PausedFrames > 30)
		{
			PauseCheckStage = 3;
			Event(TEXT("BUG"), TEXT("P did not pause the game"));
		}
		break;
	case 2:
		if (!bPaused)
		{
			PauseCheckStage = 3;
			Event(TEXT("PauseCheck"), TEXT("P pauses and resumes: yes"));
		}
		else if (++PausedFrames > 60)
		{
			PauseCheckStage = 3;
			Event(TEXT("BUG"), TEXT("P did not resume the game"));
			PC->ServerRequestPause(false);
		}
		break;
	default:
		break;
	}
}

void AHeroPlaytestBot::BeginPlay()
{
	Super::BeginPlay();
	StartTime = GetWorld()->GetTimeSeconds();
	FParse::Value(FCommandLine::Get(), TEXT("HeroPlaytestMaxSeconds="), MaxMatchSeconds);
	bShots = FParse::Param(FCommandLine::Get(), TEXT("HeroPlaytestShots"));
	FParse::Value(FCommandLine::Get(), TEXT("HeroPlaytestShotEvery="), ShotEvery);
	bGearFirst = FParse::Param(FCommandLine::Get(), TEXT("HeroPlaytestGearFirst"));
	bGamepad = FParse::Param(FCommandLine::Get(), TEXT("HeroPlaytestGamepad"));
	Event(TEXT("BotStarted"), FString::Printf(TEXT("max_seconds=%.0f input=%s"), MaxMatchSeconds, bGamepad ? TEXT("gamepad") : TEXT("keyboard_mouse")));
}

float AHeroPlaytestBot::Now() const
{
	return GetWorld()->GetTimeSeconds() - StartTime;
}

void AHeroPlaytestBot::Event(const TCHAR* Name, const FString& Details)
{
	UE_LOG(LogHeroRTS, Display, TEXT("PLAYTEST|EVENT|%.1f|%s|%s"), Now(), Name, *Details);
	static const TSet<FString> ShotEvents = { TEXT("Built"), TEXT("UnitReady"), TEXT("RaidStart"), TEXT("RespawnTest"),
		TEXT("Age2"), TEXT("Age3"), TEXT("WarCry"), TEXT("EnemyTownHallRazed"), TEXT("MatchWon"), TEXT("ArmyOrder"), TEXT("GearStart"), TEXT("GearOpen"), TEXT("GearTaken") };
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
		const FVector Eye = Focus + FVector(-600.f, -3600.f, 3000.f);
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
	PumpStick();
	TickPauseCheck();
	TickNavCheck();
	if (!bSolidsChecked && bRespawnTestDone)
	{
		bSolidsChecked = true;
		CheckSolidsBlockNav();
	}
	if (PC->IsPaused())
	{
		return;
	}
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

	// The match must start unaided: the town hall must be affordable and there must be resources.
	const FResourceAmount TownHallCost = AHeroBuilding::GetCostOf(AHeroTownHall::StaticClass());
	Event(TEXT("StartCheck"), FString::Printf(TEXT("can_afford_town_hall=%s resource_nodes=%d"),
		PS->CanAfford(TownHallCost) ? TEXT("yes") : TEXT("NO"), Nodes));
	if (!PS->CanAfford(TownHallCost) || Nodes == 0)
	{
		Event(TEXT("BUG"), TEXT("the match cannot start without help"));
		Finish(TEXT("FAIL_CANNOT_START"));
		return;
	}
	for (TActorIterator<AResourceNode> It(World); It; ++It)
	{
		UE_LOG(LogHeroRTS, Display, TEXT("PLAYTEST|ENT|ResourceNode_%s|%.0f|%.0f|%.0f|amount=%d"),
			It->GetResourceType() == EHeroResource::Wood ? TEXT("Wood") : TEXT("Stone"),
			It->GetActorLocation().X, It->GetActorLocation().Y, It->GetActorLocation().Z, It->GetRemaining());
	}
	for (TActorIterator<AEnemyCommander> It(World); It; ++It) { Commander = *It; }
	if (!Commander)
	{
		Event(TEXT("BUG"), TEXT("no enemy commander: the enemy will never attack"));
	}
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

// ---------------------------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------------------------

void AHeroPlaytestBot::PressKey(const FKey& Key)
{
	const FKey Sent = PadFor(Key);
	PadButtonPresses += Sent.IsGamepadKey() && !Key.IsGamepadKey() ? 1 : 0;
	QueuedKeys.Add(Sent);
}

FKey AHeroPlaytestBot::PadFor(const FKey& Key) const
{
	if (!bGamepad || Key.IsGamepadKey())
	{
		return Key;
	}
	// The Xbox layout in docs/controls.md.
	if (Key == EKeys::Tab)  { return EKeys::Gamepad_Special_Left; }  // View: toggle view
	if (Key == EKeys::P)    { return EKeys::Gamepad_Special_Right; } // Menu: pause
	if (Key == EKeys::V)    { return EKeys::Gamepad_DPad_Down; }     // train worker
	if (Key == EKeys::T)    { return EKeys::Gamepad_FaceButton_Top; } // Y: train soldier
	if (Key == EKeys::U)    { return EKeys::Gamepad_DPad_Right; }    // next age
	if (Key == EKeys::F)    { return EKeys::Gamepad_FaceButton_Top; } // Y: War Cry
	if (Key == EKeys::Q)    { return EKeys::Gamepad_RightShoulder; } // RB: Shield Bash
	if (Key == EKeys::LeftMouseButton)
	{
		// Third person: X swings. Command view: A selects.
		return PC && PC->IsInCommandView() ? EKeys::Gamepad_FaceButton_Bottom : EKeys::Gamepad_FaceButton_Left;
	}
	UE_LOG(LogHeroRTS, Warning, TEXT("PLAYTEST|EVENT|%.1f|BUG|no pad button for key %s"), Now(), *Key.ToString());
	return Key;
}

void AHeroPlaytestBot::SetPadPanTarget(const FVector& Target, float Tolerance)
{
	PadPanTarget = Target;
	PadPanTolerance = Tolerance;
	bPadPanning = true;
	bPadArrived = false;
}

void AHeroPlaytestBot::PumpStick()
{
	if (!bGamepad || !PC)
	{
		return;
	}
	PadStick = FVector2D::ZeroVector;
	if (bPadPanning && PC->IsInCommandView() && PC->GetCommandCamera())
	{
		FHitResult Hit;
		if (PC->GetCommandCursorHit(Hit))
		{
			FVector Delta = PadPanTarget - Hit.ImpactPoint;
			Delta.Z = 0.f;
			const float Dist = Delta.Size();
			bPadArrived = Dist <= PadPanTolerance;
			if (!bPadArrived)
			{
				// Push the stick toward the target, gently when close (the camera lags a little).
				const FRotationMatrix Yaw(FRotator(0.f, PC->GetCommandCamera()->GetActorRotation().Yaw, 0.f));
				const FVector Forward = Yaw.GetUnitAxis(EAxis::X);
				const FVector Right = Yaw.GetUnitAxis(EAxis::Y);
				const FVector2D Dir(FVector::DotProduct(Delta, Right) / Dist, FVector::DotProduct(Delta, Forward) / Dist);
				PadStick = Dir * FMath::Clamp(Dist / 2500.f, 0.3f, 1.f);
			}
		}
	}
	const bool bNonZero = !PadStick.IsNearlyZero();
	if (bNonZero || bPadStickNonZero)
	{
		FInputKeyEventArgs X = FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftX, IE_Axis, PadStick.X);
		FInputKeyEventArgs Y = FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftY, IE_Axis, PadStick.Y);
		PC->InputKey(X);
		PC->InputKey(Y);
	}
	bPadStickNonZero = bNonZero;
}

void AHeroPlaytestBot::ResetPadJob()
{
	PadJob = FPadJob();
	bPadPanning = false;
	bPadArrived = false;
}

bool AHeroPlaytestBot::TryPlaceWithPad(int32 Index, const TCHAR* Name, const FVector& Preferred)
{
	UWorld* World = GetWorld();
	UClass* Class = Placement->GetBuildableClass(Index).Get();
	if (!Class)
	{
		return false;
	}
	if (PadJob.Phase == EPadPhase::None)
	{
		// Pick the first spot near the preferred one that the rules accept (what a player sees as a
		// green ghost), then drive the reticle there with the left stick.
		bool bFound = false;
		for (int32 Ring = 0; Ring < 8 && !bFound; ++Ring)
		{
			const int32 Steps = Ring == 0 ? 1 : Ring * 8;
			for (int32 i = 0; i < Steps && !bFound; ++i)
			{
				const float Angle = (2.f * PI * i) / Steps;
				const FVector At = Preferred + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Ring * 300.f;
				const bool bBad = PadBadSpots.ContainsByPredicate([&At](const FVector& B) { return FVector::Dist2D(B, At) < 150.f; });
				if (!bBad && HeroBuildingPlacement::CanPlace(World, PS, Class, At, 0.f, nullptr) == EBuildingPlaceResult::Ok)
				{
					PadJob.Target = At;
					bFound = true;
				}
			}
		}
		if (!bFound)
		{
			Event(TEXT("BUG"), FString::Printf(TEXT("pad: no green spot for %s near %s"), Name, *Preferred.ToCompactString()));
			bPadPlaceGaveUp = true;
			return false;
		}
		PadJob.Phase = EPadPhase::Pan;
		PadJob.Index = Index;
		PadJob.Name = Name;
		PadJob.Started = PadJob.PhaseStart = Now();
		PadJob.CountBefore = CountMine(Class);
		SetPadPanTarget(PadJob.Target, 100.f);
	}
	if (PadJob.Index != Index || PadJob.Phase == EPadPhase::OrderSelect || PadJob.Phase == EPadPhase::OrderPan || PadJob.Phase == EPadPhase::OrderCheck)
	{
		return false; // Busy with something else.
	}
	if (LastPadPlaceStep == Now())
	{
		return false; // Already stepped this think (ThinkEconomy drives a running job first).
	}
	LastPadPlaceStep = Now();
	if (PadJob.Phase != EPadPhase::Verify && Now() - PadJob.Started > 30.f)
	{
		Event(TEXT("BUG"), FString::Printf(TEXT("pad: placing %s took over 30 s (phase %d), giving up on that spot"), Name, (int32)PadJob.Phase));
		PadBadSpots.Add(PadJob.Target);
		ResetPadJob();
		return false;
	}

	switch (PadJob.Phase)
	{
	case EPadPhase::Pan:
		if (bPadArrived)
		{
			bPadPanning = false;
			PadJob.Phase = EPadPhase::Open;
			PadJob.PhaseStart = Now();
		}
		break;
	case EPadPhase::Open:
		// D-pad up cycles the ghost through the buildable list until it shows the one we want.
		if (Placement->GetPlacingIndex() == Index)
		{
			PadJob.Phase = EPadPhase::Confirm;
			PadJob.PhaseStart = Now();
		}
		else if (QueuedKeys.Num() == 0 && HeldKeys.Num() == 0)
		{
			PressKey(EKeys::Gamepad_DPad_Up);
		}
		break;
	case EPadPhase::Confirm:
		if (Placement->GetPreviewResult() == EBuildingPlaceResult::Ok && QueuedKeys.Num() == 0)
		{
			PressKey(EKeys::Gamepad_FaceButton_Bottom); // A: place
			PadJob.Phase = EPadPhase::Verify;
			PadJob.PhaseStart = Now();
		}
		else if (Now() - PadJob.PhaseStart > 1.f)
		{
			Event(TEXT("PadPlaceRetry"), FString::Printf(TEXT("%s ghost not green at %s (%s), B and try another spot"), Name,
				*PadJob.Target.ToCompactString(), HeroBuildingPlacement::ResultToString(Placement->GetPreviewResult())));
			PressKey(EKeys::Gamepad_FaceButton_Right); // B: cancel
			PadBadSpots.Add(PadJob.Target);
			ResetPadJob();
		}
		break;
	case EPadPhase::Verify:
		if (CountMine(Class) > PadJob.CountBefore)
		{
			AHeroBuilding* Built = nullptr;
			for (TActorIterator<AHeroBuilding> It(World); It; ++It)
			{
				if (It->IsA(Class) && It->GetOwningPlayer() == PS && (!Built || FVector::Dist2D(It->GetActorLocation(), PadJob.Target) < FVector::Dist2D(Built->GetActorLocation(), PadJob.Target)))
				{
					Built = *It;
				}
			}
			++PadPlacements;
			if (Built)
			{
				Event(TEXT("Built"), FString::Printf(TEXT("%s at %s hp=%.0f with the pad (reticle %.0f cm off) | now %s"), Name,
					*Built->GetActorLocation().ToCompactString(), Built->GetMaxHealth(), FVector::Dist2D(Built->GetActorLocation(), PadJob.Target),
					*Res(PS->GetResources())));
				UE_LOG(LogHeroRTS, Display, TEXT("PLAYTEST|ENT|%s|%.0f|%.0f|%.0f|mine"), Name,
					Built->GetActorLocation().X, Built->GetActorLocation().Y, Built->GetActorLocation().Z);
				if (AHeroTownHall* TH = Cast<AHeroTownHall>(Built)) { MyTownHall = TH; }
				if (AHeroBarracks* B = Cast<AHeroBarracks>(Built)) { MyBarracks = B; }
			}
			Milestones.Add(Name, Now());
			ResetPadJob();
			return true;
		}
		if (Now() - PadJob.PhaseStart > 3.f)
		{
			Event(TEXT("PadPlaceRetry"), FString::Printf(TEXT("%s: A pressed but nothing was built (%s)"), Name,
				HeroBuildingPlacement::ResultToString(Placement->GetPreviewResult())));
			PadBadSpots.Add(PadJob.Target);
			if (Placement->IsPlacing()) { PressKey(EKeys::Gamepad_FaceButton_Right); }
			ResetPadJob();
		}
		break;
	default:
		break;
	}
	return false;
}

void AHeroPlaytestBot::ThinkPadOrder()
{
	UArmySubsystem* Army = GetWorld()->GetSubsystem<UArmySubsystem>();
	const bool bOrderPhase = PadJob.Phase == EPadPhase::OrderSelect || PadJob.Phase == EPadPhase::OrderPan || PadJob.Phase == EPadPhase::OrderCheck;
	if (!PendingArmyGoal || !Army || !IsAlive(PendingArmyGoal))
	{
		if (bOrderPhase) { ResetPadJob(); }
		PendingArmyGoal = nullptr;
		return;
	}
	if (!PC->IsInCommandView())
	{
		return;
	}
	if (PadJob.Phase == EPadPhase::None)
	{
		PadJob.Phase = EPadPhase::OrderSelect;
		PadJob.Started = PadJob.PhaseStart = Now();
	}
	else if (!bOrderPhase)
	{
		return; // A building is being placed; the order waits.
	}
	if (Now() - PadJob.Started > 25.f)
	{
		Event(TEXT("BUG"), FString::Printf(TEXT("pad: army order on %s took over 25 s (phase %d)"), *PendingArmyGoal->GetClass()->GetName(), (int32)PadJob.Phase));
		PendingArmyGoal = nullptr;
		ResetPadJob();
		return;
	}
	switch (PadJob.Phase)
	{
	case EPadPhase::OrderSelect:
		if (QueuedKeys.Num() == 0 && HeldKeys.Num() == 0)
		{
			PressKey(EKeys::Gamepad_LeftShoulder); // LB: whole army
			PadJob.Phase = EPadPhase::OrderPan;
			PadJob.PhaseStart = Now();
			SetPadPanTarget(PendingArmyGoal->GetActorLocation(), 150.f);
		}
		break;
	case EPadPhase::OrderPan:
	{
		FHitResult Hit;
		const bool bOnGoal = PC->GetCommandCursorHit(Hit) && Hit.GetActor() == PendingArmyGoal;
		if ((bOnGoal || bPadArrived) && QueuedKeys.Num() == 0)
		{
			bPadPanning = false;
			PressKey(EKeys::Gamepad_FaceButton_Left); // X: order
			PadJob.Phase = EPadPhase::OrderCheck;
			PadJob.PhaseStart = Now();
			PadJob.Name = bOnGoal ? TEXT("on target") : TEXT("reticle NOT on target");
		}
		break;
	}
	case EPadPhase::OrderCheck:
		if (Now() - PadJob.PhaseStart > 0.5f)
		{
			const TArray<AHeroUnit*> Units = Army->GetUnitsOf(PS);
			int32 Attacking = 0;
			for (const AHeroUnit* Unit : Units)
			{
				Attacking += (Unit->GetOrder().Type == EHeroUnitOrderType::Attack && Unit->GetOrder().Target.Get() == PendingArmyGoal) ? 1 : 0;
			}
			++PadOrders;
			Event(TEXT("ArmyOrder"), FString::Printf(TEXT("pad LB then X on %s (%s): %d of %d units now attacking it"),
				*PendingArmyGoal->GetClass()->GetName(), *PadJob.Name, Attacking, Units.Num()));
			PendingArmyGoal = nullptr;
			ResetPadJob();
		}
		break;
	default:
		break;
	}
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
	ThinkGear();
	ThinkHeroGoal();
}

bool AHeroPlaytestBot::WantsCommandView() const
{
	if (!PS)
	{
		return false;
	}
	if (!bTownHallPlaced || PendingArmyGoal || WantsWorker() || WantsAge() || PadJob.Phase != EPadPhase::None)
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
	if (bGamepad)
	{
		return TryPlaceWithPad(Index, Name, Preferred);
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

	// A building the pad is already placing finishes first, even if it is no longer affordable on
	// paper (the price is paid the moment it goes down).
	const bool bPadPlacing = bGamepad && PadJob.Index != INDEX_NONE
		&& (PadJob.Phase == EPadPhase::Pan || PadJob.Phase == EPadPhase::Open || PadJob.Phase == EPadPhase::Confirm || PadJob.Phase == EPadPhase::Verify);
	if (PC->IsInCommandView() && bPadPlacing && bTownHallPlaced)
	{
		const int32 Index = PadJob.Index;
		const FString Name = PadJob.Name;
		if (TryPlaceWithPad(Index, *Name, PadJob.Target))
		{
			bBarracksPlaced |= Index == 1;
			bTowerPlaced |= Index == 2;
		}
	}
	if (PC->IsInCommandView())
	{
		if (!bTownHallPlaced)
		{
			bTownHallPlaced = TryPlace(0, TEXT("TownHall"), StartLocation + Back * 900.f);
			if (bTownHallPlaced)
			{
				int32 Workers = 0;
				FString Jobs;
				for (TActorIterator<AHeroWorker> It(World); It; ++It)
				{
					++Workers;
					Jobs += It->GetWorkingResource() == EHeroResource::Wood ? TEXT("wood ") : TEXT("stone ");
				}
				Event(TEXT("StartingWorkers"), FString::Printf(TEXT("%d workers came with the town hall: %s"), Workers, *Jobs));
			}
			else if (!bGamepad || bPadPlaceGaveUp)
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

		// Train workers with the V key: a few straight away, more once the barracks stands.
		if (WantsWorker() && QueuedKeys.Num() == 0)
		{
			++WorkerPresses;
			PressKey(EKeys::V);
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

	// Age 2 with the U key (command view), as soon as the barracks and tower are up and it is affordable.
	if (!bAgeBought && AgeKeyPressedAt >= 0.f && Now() - AgeKeyPressedAt > 0.3f)
	{
		if (PS->GetFactionAge() == EFactionAge::Age2)
		{
			bAgeBought = true;
			Milestones.Add(TEXT("Age2"), Now());
			const AHeroCharacter* Hero = GetHero();
			Event(TEXT("Age2"), FString::Printf(TEXT("bought with the U key: %s -> %s weapon_age=%s level=%d"),
				*Res(AgeCostBefore), *Res(PS->GetResources()), Hero ? AgeName(Hero->GetWeaponAge()) : TEXT("?"), PS->GetHeroLevel()));
		}
		else if (++AgeKeyFailures == 3)
		{
			Event(TEXT("BUG"), TEXT("pressed U three times with enough resources and the age did not change"));
		}
		AgeKeyPressedAt = -1.f;
	}
	// Age 3 the same way, later.
	if (bAgeBought && !bAge3Bought && AgeKeyPressedAt >= 0.f && Now() - AgeKeyPressedAt > 0.3f)
	{
		if (PS->GetFactionAge() == EFactionAge::Age3)
		{
			bAge3Bought = true;
			Milestones.Add(TEXT("Age3"), Now());
			const AHeroCharacter* Hero = GetHero();
			Event(TEXT("Age3"), FString::Printf(TEXT("bought with the U key: %s -> %s weapon_age=%s shield=%s level=%d"),
				*Res(AgeCostBefore), *Res(PS->GetResources()), Hero ? AgeName(Hero->GetWeaponAge()) : TEXT("?"),
				Hero && Hero->HasShieldEquipped() ? TEXT("yes") : TEXT("no"), PS->GetHeroLevel()));
		}
		else if (++AgeKeyFailures == 3)
		{
			Event(TEXT("BUG"), TEXT("pressed U three times for Age 3 with enough resources and the age did not change"));
		}
		AgeKeyPressedAt = -1.f;
	}
	if ((WantsAge() || WantsAge3()) && PC->IsInCommandView() && QueuedKeys.Num() == 0 && AgeKeyPressedAt < 0.f)
	{
		AgeCostBefore = PS->GetResources();
		AgeKeyPressedAt = Now();
		PressKey(EKeys::U);
	}
}

bool AHeroPlaytestBot::WantsAge() const
{
	if (bAgeBought || !bBarracksPlaced || !bTowerPlaced || AgeKeyFailures >= 3)
	{
		return false;
	}
	const UHeroProgressionComponent* Progression = UHeroProgressionComponent::Find(PS);
	return Progression && Progression->CanAdvanceAge();
}

bool AHeroPlaytestBot::WantsAge3() const
{
	if (!bAgeBought || bAge3Bought || AgeKeyFailures >= 3 || PS->GetFactionAge() != EFactionAge::Age2)
	{
		return false;
	}
	const UHeroProgressionComponent* Progression = UHeroProgressionComponent::Find(PS);
	if (!Progression || !Progression->CanAdvanceAge())
	{
		return false;
	}
	const FResourceAmount Cost = Progression->GetNextAgeCost();
	return PS->CanAfford(FResourceAmount(Cost.Wood + 150, Cost.Stone));
}

bool AHeroPlaytestBot::WantsWorker() const
{
	if (!MyTownHall || MyTownHall->IsDestroyed() || MyTownHall->GetWorkerQueueLength() > 0)
	{
		return false;
	}
	const int32 Workers = AHeroTownHall::CountWorkers(GetWorld(), PS->GetTeamId());
	const FResourceAmount Cost = MyTownHall->GetWorkerCost();
	// A few at once; more after the barracks, keeping enough back for it first.
	if (Workers < 5)
	{
		return PS->CanAfford(Cost);
	}
	if (Workers < 8 && bBarracksPlaced)
	{
		return PS->CanAfford(FResourceAmount(Cost.Wood + 50, Cost.Stone));
	}
	return false;
}

void AHeroPlaytestBot::ThinkTests()
{
	UWorld* World = GetWorld();
	AHeroRTSGameMode* GM = World->GetAuthGameMode<AHeroRTSGameMode>();
	UArmySubsystem* Army = World->GetSubsystem<UArmySubsystem>();

	// 1. The enemy's first attack wave: does it come, does the tower shoot, does the army fight
	//    back on its own, does XP come in?
	if (!bRaidSpawned && Commander && Commander->GetWavesLaunched() > 0)
	{
		bRaidSpawned = true;
		RaidStartTime = Now();
		Milestones.Add(TEXT("RaidStart"), Now());
		for (AHeroUnit* Unit : Commander->GetAttackers())
		{
			Raiders.Add(Unit);
		}
		const AActor* Goal = Commander->FindWaveGoal();
		Event(TEXT("RaidStart"), FString::Printf(TEXT("enemy wave 1: %d units heading for %s; my army %d, tower %s"),
			Raiders.Num(), *GetNameSafe(Goal), Army ? Army->GetArmySize(PS) : -1, bTowerPlaced ? TEXT("up") : TEXT("not built")));
	}
	if (!bRaidSpawned && (!Commander || Now() > 600.f))
	{
		bRaidSpawned = bRaidOver = true;
		Event(TEXT("BUG"), TEXT("no enemy wave came within 10 minutes"));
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
				Now() - RaidStartTime, Army ? Army->GetArmySize(PS) : -1, TowerHp,
				UHeroProgressionComponent::Find(PS) ? UHeroProgressionComponent::Find(PS)->GetXP() : -1));
		}
		else if (Now() - RaidStartTime > 240.f)
		{
			bRaidOver = true;
			Event(TEXT("BUG"), FString::Printf(TEXT("%d raiders still alive after 4 minutes"), Alive));
		}
	}

	// 0. Does left click in command view also swing the hero's sword?
	if (!bClickCheckDone && ClickCheckAt >= 0.f)
	{
		if (!PC->IsInCommandView() || !GetHero())
		{
			// Left command view (or died) before the check finished: the swing may be a third-person one. Retry.
			ClickCheckAt = -1.f;
		}
		else if (Now() - ClickCheckAt > 0.3f)
		{
			bClickCheckDone = true;
			// The combo index moves on its own as the combo window runs out, so compare swing start times.
			const bool bSwung = GetHero()->GetLastSwingTime() != ClickCheckSwingTime;
			Event(TEXT("InputCheck"), FString::Printf(TEXT("left click in command view swings the hero: %s"),
				bSwung ? TEXT("YES") : TEXT("no")));
		}
	}
	else if (!bClickCheckDone && bTownHallPlaced && PC->IsInCommandView() && GetHero() && QueuedKeys.Num() == 0 && HeldKeys.Num() == 0)
	{
		ClickCheckAt = Now();
		ClickCheckSwingTime = GetHero()->GetLastSwingTime();
		PressKey(EKeys::LeftMouseButton);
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

AHeroUnit* AHeroPlaytestBot::FindNearestEnemyUnit(const FVector& Around, float Radius) const
{
	AHeroUnit* Best = nullptr;
	float BestDist = Radius;
	for (TActorIterator<AHeroUnit> It(GetWorld()); It; ++It)
	{
		if (IsAlive(*It) && It->GetTeamId() != PS->GetTeamId() && !It->IsA<AGearGuard>())
		{
			const float D = FVector::Dist2D(Around, It->GetActorLocation());
			if (D < BestDist) { BestDist = D; Best = *It; }
		}
	}
	return Best;
}

void AHeroPlaytestBot::ThinkGear()
{
	if (bGearDone)
	{
		return;
	}
	if (!bGearOpenSeen && IsValid(GearChest) && GearChest->IsOpen())
	{
		bGearOpenSeen = true;
		Event(TEXT("GearOpen"), HeroGear::GetName(GearChest->GetGear()).ToString());
	}
	const TArray<EHeroGear> Held = PS->GetGear();
	if (Held.Num() > GearHeld)
	{
		GearHeld = Held.Num();
		const AHeroCharacter* Hero = GetHero();
		Milestones.Add(TEXT("GearTaken"), Now());
		Event(TEXT("GearTaken"), FString::Printf(TEXT("%s (%s) %.0fs after setting out, hero hp=%.0f/%.0f damage x%.2f gather x%.2f train x%.2f"),
			*HeroGear::GetName(PS->GetLastGear()).ToString(), *HeroGear::GetDescription(PS->GetLastGear()).ToString(), Now() - GearStartTime,
			Hero ? Hero->GetHealth() : -1.f, Hero ? Hero->GetMaxHealth() : -1.f, HeroGear::GetDamageMultiplier(Hero),
			HeroGear::GetGatherSpeed(PS), HeroGear::GetTrainSpeed(PS)));
		bGearDone = true;
	}
	else if ((bRespawnTestDone || (bGearFirst && bTownHallPlaced)) && GearStartTime < 0.f)
	{
		// Set out for the nearest chest once the first raid and the respawn check are over.
		int32 Chests = 0;
		float Best = MAX_flt;
		for (TActorIterator<AGearCache> It(GetWorld()); It; ++It)
		{
			++Chests;
			const float D = FVector::Dist2D(It->GetActorLocation(), StartLocation);
			if (D < Best) { Best = D; GearChest = *It; }
		}
		GearStartTime = Now();
		if (GearChest)
		{
			Event(TEXT("GearStart"), FString::Printf(TEXT("%d chests on the map, going for the one at %s with %d guards"), Chests,
				*GearChest->GetActorLocation().ToCompactString(), GearChest->GetLivingGuards()));
		}
		else
		{
			bGearDone = true;
			Event(TEXT("GearStart"), TEXT("no chests on this map"));
		}
	}
	else if (GearStartTime >= 0.f && Now() - GearStartTime > 240.f)
	{
		bGearDone = true;
		Event(TEXT("BUG"), TEXT("no gear picked up within 4 minutes of setting out"));
	}
}

AActor* AHeroPlaytestBot::PickGearGoal()
{
	if (bGearDone || !IsValid(GearChest))
	{
		return nullptr;
	}
	if (GearChest->IsOpen())
	{
		return GearChest;
	}
	const AHeroCharacter* Hero = GetHero();
	AActor* Best = nullptr;
	for (AGearGuard* Guard : GearChest->GetGuards())
	{
		if (IsAlive(Guard) && (!Best || Dist2D(Hero, Guard) < Dist2D(Hero, Best)))
		{
			Best = Guard;
		}
	}
	return Best;
}

AProgressionStandIn* AHeroPlaytestBot::FindNearestAliveDummy() const
{
	AProgressionStandIn* Best = nullptr;
	float BestDist = MAX_flt;
	const AHeroCharacter* Hero = GetHero();
	for (TActorIterator<ATargetDummy> It(GetWorld()); It; ++It)
	{
		// Only this base's own dummies: another hold's are across the map.
		if (!It->IsDead() && FVector::Dist2D(StartLocation, It->GetActorLocation()) < 5000.f)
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
	// Like a player would: wait for a full army at hero level 3 or more (the enemy now defends).
	if (!bAssault && bAgeBought && bRespawnTestDone && bGearDone && Army
		&& ((Army->GetArmySize(PS) >= Army->GetArmyCap(PS) && PS->GetHeroLevel() >= 3) || Now() > MaxMatchSeconds * 0.6f))
	{
		bAssault = true;
		AssaultStartTime = Now();
		EnemyTownHallHealthAtAssault = EnemyTownHall->GetHealth();
		Milestones.Add(TEXT("AssaultStart"), Now());
		Event(TEXT("AssaultStart"), FString::Printf(TEXT("army=%d/%d level=%d age=%s enemy_th_hp=%.0f"), Army->GetArmySize(PS),
			Army->GetArmyCap(PS), PS->GetHeroLevel(), AgeName(PS->GetFactionAge()), EnemyTownHall->GetHealth()));
	}

	AActor* Goal = nullptr;
	AActor* ArmyGoal = nullptr;
	if (bAssault)
	{
		// The army clears defenders near the enemy base first, then the town hall, then the hero.
		ArmyGoal = FindNearestEnemyUnit(EnemyBase, 2000.f);
		if (!ArmyGoal)
		{
			ArmyGoal = IsAlive(EnemyTownHall) ? static_cast<AActor*>(EnemyTownHall) : static_cast<AActor*>(EnemyHero);
		}
		// The hero fights the enemy hero when it comes close, otherwise whatever is nearest.
		Goal = ArmyGoal;
		if (Hero && IsAlive(EnemyHero) && Dist2D(Hero, EnemyHero) < 900.f)
		{
			Goal = EnemyHero;
		}
		else if (AActor* Near = Hero ? FindNearestEnemyUnit(Hero->GetActorLocation(), 700.f) : nullptr)
		{
			Goal = Near;
		}
	}
	else
	{
		// Defend the base from raiders; otherwise train on the dummies for XP until the assault.
		Goal = MyTownHall ? FindNearestEnemyUnit(MyTownHall->GetActorLocation(), 2500.f) : nullptr;
		if (!Goal)
		{
			Goal = PickGearGoal();
		}
		if (!Goal)
		{
			Goal = FindNearestAliveDummy();
		}
	}

	// Order the army at its goal: select every unit and right-click the target, as in command view
	// (the server ignores orders from third-person view, so switch first).
	if (bAssault && ArmyGoal && ArmyGoal != LastArmyGoal)
	{
		LastArmyGoal = ArmyGoal;
		PendingArmyGoal = ArmyGoal;
	}
	if (bAssault && Army && PendingArmyGoal && !IsAlive(PendingArmyGoal))
	{
		PendingArmyGoal = nullptr;
	}
	if (bGamepad)
	{
		if (bAssault)
		{
			ThinkPadOrder();
		}
	}
	else if (bAssault && Army && PendingArmyGoal && PC->IsInCommandView() && PC->GetArmyCommand())
	{
		AActor* OrderGoal = PendingArmyGoal;
		PendingArmyGoal = nullptr;
		TArray<AHeroUnit*> Units = Army->GetUnitsOf(PS);
		PC->GetArmyCommand()->SelectUnits(Units, false);
		FHitResult Hit;
		Hit.HitObjectHandle = FActorInstanceHandle(OrderGoal);
		Hit.Location = Hit.ImpactPoint = OrderGoal->GetActorLocation();
		Hit.bBlockingHit = true;
		const bool bSent = PC->GetArmyCommand()->HandleOrderClick(Hit);
		int32 Attacking = 0;
		for (const AHeroUnit* Unit : Units)
		{
			Attacking += (Unit->GetOrder().Type == EHeroUnitOrderType::Attack && Unit->GetOrder().Target.Get() == OrderGoal) ? 1 : 0;
		}
		Event(TEXT("ArmyOrder"), FString::Printf(TEXT("attack %s with %d units: %s, %d now attacking it"), *OrderGoal->GetClass()->GetName(),
			Units.Num(), bSent ? TEXT("sent") : TEXT("NOT SENT"), Attacking));
	}
	HeroTarget = Goal;

	// War Cry when the army is close, during the assault.
	int32 UnitsNearHero = 0;
	if (Army && Hero)
	{
		for (const AHeroUnit* Unit : Army->GetUnitsOf(PS)) { UnitsNearHero += Dist2D(Unit, Hero) < 1000.f ? 1 : 0; }
	}
	// F is a third-person key: in command view it does nothing.
	if (bAssault && Hero && bAgeBought && Goal && !PC->IsInCommandView() && Dist2D(Hero, Goal) < 1500.f && UnitsNearHero >= 3)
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

FVector AHeroPlaytestBot::NextStepTowards(const AHeroCharacter* Hero, const AActor* Goal)
{
	if (StepGoal.Get() != Goal || Now() - StepTime > 0.3f)
	{
		StepGoal = Goal;
		StepTime = Now();
		FVector Beside;
		const FVector End = !Goal->IsA<APawn>() && HeroNavigation::FindApproachPoint(GetWorld(), Hero->GetActorLocation(), Goal, 60.f, Beside)
			? Beside : Goal->GetActorLocation();
		StepPoint = HeroNavigation::PointAlongPath(GetWorld(), Hero->GetActorLocation(), End, 100.f);
	}
	return StepPoint;
}

void AHeroPlaytestBot::TickNavCheck()
{
	// The game builds the navmesh when the map loads; give it up to a minute.
	const UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const bool bBuilding = NavSys && NavSys->GetNumRemainingBuildTasks() > 0;
	if (bNavChecked || Now() < 5.f || (bBuilding && Now() < 60.f))
	{
		return;
	}
	bNavChecked = true;
	if (!HeroNavigation::HasNavMesh(GetWorld()))
	{
		Event(TEXT("NavCheck"), TEXT("this map has no navmesh: everyone walks in straight lines"));
		return;
	}
	FVector Beside = EnemyBase;
	HeroNavigation::FindApproachPoint(GetWorld(), StartLocation, EnemyTownHall, 60.f, Beside);
	const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), StartLocation, Beside);
	const bool bReaches = Path && Path->IsValid() && !Path->IsPartial();
	Event(bReaches ? TEXT("NavCheck") : TEXT("BUG"), FString::Printf(TEXT("path to the enemy town hall: %s, %.0f cm for %.0f cm in a straight line, checked with %d tiles left to build"),
		bReaches ? TEXT("yes") : TEXT("NO"), Path ? Path->GetPathLength() : -1.0, FVector::Dist2D(StartLocation, Beside), NavSys ? NavSys->GetNumRemainingBuildTasks() : 0));
}

void AHeroPlaytestBot::CheckSolidsBlockNav()
{
	const UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!NavSys || !HeroNavigation::HasNavMesh(GetWorld()))
	{
		return;
	}
	int32 Checked = 0, Walkable = 0;
	FString Names;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->IsA<AHeroBuilding>() || It->IsA<AProgressionStandIn>() || It->IsA<AResourceNode>())
		{
			++Checked;
			const FBox Bounds = It->GetComponentsBoundingBox();
			// The middle, and for buildings (which fill their box) all the way out to the walls.
			const AHeroBuilding* Building = Cast<AHeroBuilding>(*It);
			const FVector Half = Building ? AHeroBuilding::GetFootprintOf(Building->GetClass()) * 0.9f : FVector::ZeroVector;
			bool bInside = false;
			for (int32 i = 0; i < 9 && !bInside; ++i)
			{
				const FVector Side = It->GetActorRotation().RotateVector(FVector(Half.X * (i % 3 - 1), Half.Y * (i / 3 - 1), 0.f));
				FNavLocation Found;
				bInside = NavSys->ProjectPointToNavigation(FVector(It->GetActorLocation().X + Side.X, It->GetActorLocation().Y + Side.Y, Bounds.Min.Z), Found, FVector(5.f, 5.f, 60.f));
			}
			if (bInside)
			{
				++Walkable;
				Names += TEXT(" ") + It->GetName();
			}
		}
	}
	Event(Walkable == 0 ? TEXT("NavCheck") : TEXT("BUG"), FString::Printf(TEXT("%d of %d buildings and resources have walkable ground inside%s"), Walkable, Checked, *Names.Left(200)));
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
	const bool bPickup = HeroTarget->IsA<AGearCache>(); // walk onto it, nothing to swing at
	if (bPickup || Edge > Range * 0.6f)
	{
		Hero->AddMovementInput((NextStepTowards(Hero, HeroTarget) - Hero->GetActorLocation()).GetSafeNormal2D(), 1.f);
		// Stuck check.
		StuckTimer += DeltaSeconds;
		if (StuckTimer > 4.f)
		{
			if (FVector::Dist2D(LastHeroLocation, Hero->GetActorLocation()) < 100.f && StuckReports < 5)
			{
				++StuckReports;
				FNavLocation OnMesh;
				const UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
				const bool bOnMesh = NavSys && NavSys->ProjectPointToNavigation(Hero->GetActorLocation(), OnMesh, FVector(10.f, 10.f, 200.f));
				const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), Hero->GetActorLocation(), HeroTarget->GetActorLocation());
				Event(TEXT("BUG"), FString::Printf(TEXT("hero stuck at %s trying to reach %s, next step %s, on navmesh %s, %s, tiles left to build %d"),
					*Hero->GetActorLocation().ToCompactString(), *HeroTarget->GetName(), *StepPoint.ToCompactString(),
					bOnMesh ? TEXT("yes") : TEXT("no"), Path && Path->IsValid() ? TEXT("path found") : TEXT("no path"), NavSys ? NavSys->GetNumRemainingBuildTasks() : -1));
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
		case EWorkerState::MovingToNode:
		case EWorkerState::MovingToPoint:
		case EWorkerState::Repairing: ++Moving; break;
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
		const FHeroRTSMatchStats Stats = PS->GetMatchStats();
		Event(TEXT("MatchWon"), FString::Printf(TEXT("winning_team=%d my_team=%d match_time=%.0f kills=%d razed=%d hero_deaths=%d trained=%d lost=%d gathered=%d/%d"),
			GS->GetWinningTeam(), PS->GetTeamId(), GS->GetMatchElapsedSeconds(), Stats.Kills, Stats.BuildingsRazed,
			Stats.HeroDeaths, Stats.UnitsTrained, Stats.UnitsLost, Stats.Gathered.Wood, Stats.Gathered.Stone));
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
	Event(TEXT("Stats"), FString::Printf(TEXT("swing_presses=%d train_presses=%d worker_presses=%d waves=%d bash_presses=%d bash_stun_seen=%s tab_presses=%d tab_works=%s"), SwingsPressed, TrainPresses, WorkerPresses, Commander ? Commander->GetWavesLaunched() : -1, BashPresses, bBashSeen ? TEXT("yes") : TEXT("no"), TabRequests, bTabKeyWorks ? TEXT("yes") : TEXT("no")));
	if (bGamepad)
	{
		Event(TEXT("PadStats"), FString::Printf(TEXT("pad_buttons=%d placements=%d army_orders=%d controller_in_pad_mode=%s"),
			PadButtonPresses, PadPlacements, PadOrders, PC && PC->IsUsingGamepad() ? TEXT("yes") : TEXT("no")));
	}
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
