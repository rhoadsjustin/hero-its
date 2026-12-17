#include "Game/HeroRTSGameMode.h"

#include "Economy/ResourceHUD.h"
#include "Economy/ResourceNode.h"
#include "Game/HeroRTSGameState.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Hero/HeroCharacter.h"
#include "HeroRTS.h"
#include "Player/HeroPlayerController.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Progression/HeroProgressionComponent.h"
#include "Progression/HeroRTSProgressionSettings.h"
#include "Progression/EnemyCommander.h"
#include "Progression/ProgressionStandIns.h"
#include "Buildings/HeroBuilding.h"
#include "Units/HeroUnit.h"
#include "TimerManager.h"

AHeroRTSGameMode::AHeroRTSGameMode()
{
	DefaultPawnClass = AHeroCharacter::StaticClass();
	PlayerControllerClass = AHeroPlayerController::StaticClass();
	PlayerStateClass = AHeroRTSPlayerState::StaticClass();
	GameStateClass = AHeroRTSGameState::StaticClass();
	HUDClass = AResourceHUD::StaticClass();
}

bool AHeroRTSGameMode::CanChangeViewMode(const AHeroPlayerController* Controller, EHeroViewMode NewMode) const
{
	if (!Controller)
	{
		return false;
	}

	// Command view is centred on the hero when entered, so a hero is required for now.
	return Controller->GetPawn() != nullptr;
}

void AHeroRTSGameMode::OnViewModeChanged(AHeroPlayerController* Controller, EHeroViewMode NewMode)
{
	if (NewMode == EHeroViewMode::Command && bStopHeroOnEnterCommandView && Controller)
	{
		if (AHeroCharacter* Hero = Controller->GetPawn<AHeroCharacter>())
		{
			Hero->GetCharacterMovement()->StopMovementImmediately();
		}
	}

	UE_LOG(LogHeroRTS, Verbose, TEXT("%s switched to %s view"),
		*GetNameSafe(Controller),
		NewMode == EHeroViewMode::Command ? TEXT("command") : TEXT("third-person"));
}

// --- Kills, XP, respawn and the win check ---

void AHeroRTSGameMode::StartPlay()
{
	Super::StartPlay();
	if (AHeroRTSGameState* GS = GetGameState<AHeroRTSGameState>())
	{
		GS->MarkMatchStarted();
	}
	SpawnResourceNodesIfMissing();
	SpawnStandInsIfMissing();
}

void AHeroRTSGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	if (AHeroRTSPlayerState* PS = NewPlayer ? NewPlayer->GetPlayerState<AHeroRTSPlayerState>() : nullptr)
	{
		UHeroProgressionComponent::FindOrAdd(PS);
		Outcome.AddTeam(PS->GetTeamId());
		// Enough to put down a town hall: without it nothing in the match can start.
		PS->AddResources(GetDefault<UHeroRTSProgressionSettings>()->StartingResources);
	}
	// Spawns the hero, which reaches SetPlayerDefaults below.
	Super::HandleStartingNewPlayer_Implementation(NewPlayer);
}

void AHeroRTSGameMode::SetPlayerDefaults(APawn* PlayerPawn)
{
	Super::SetPlayerDefaults(PlayerPawn);
	AController* PC = PlayerPawn ? PlayerPawn->GetController() : nullptr;
	if (const AHeroRTSPlayerState* PS = PC ? PC->GetPlayerState<AHeroRTSPlayerState>() : nullptr)
	{
		RegisterHero(PlayerPawn, PS->GetTeamId(), PC);
	}
}

void AHeroRTSGameMode::RegisterTownHall(AActor* TownHall, uint8 TeamId)
{
	if (!TownHall || StandingTownHalls.Contains(TownHall))
	{
		return;
	}
	StandingTownHalls.Add(TownHall, TeamId);
	TownHall->OnDestroyed.AddUniqueDynamic(this, &AHeroRTSGameMode::HandleTrackedActorDestroyed);
	Outcome.TownHallBuilt(TeamId);
	CheckForWinner();
}

void AHeroRTSGameMode::RegisterHero(AActor* Hero, uint8 TeamId, AController* HeroController)
{
	if (!Hero)
	{
		return;
	}
	LivingHeroes.Add(Hero, FTrackedHero{ TeamId, HeroController });
	Hero->OnDestroyed.AddUniqueDynamic(this, &AHeroRTSGameMode::HandleTrackedActorDestroyed);
	Outcome.HeroRespawned(TeamId);
	CheckForWinner();
}

int32 AHeroRTSGameMode::GetXPForKill(const AActor* Victim) const
{
	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	if (!Victim)
	{
		return 0;
	}
	if (LivingHeroes.Contains(Victim))
	{
		return Settings->XPForHero;
	}
	if (StandingTownHalls.Contains(Victim))
	{
		return Settings->XPForTownHall;
	}
	if (Victim->IsA<ATargetDummy>())
	{
		return Settings->XPForTargetDummy;
	}
	// GUESS: anything else that moves is a unit; anything that does not is a building.
	return Victim->IsA<APawn>() ? Settings->XPForUnit : Settings->XPForBuilding;
}

void AHeroRTSGameMode::ReportKill(AActor* Victim, AController* Killer)
{
	if (!Victim || bMatchOver)
	{
		return;
	}

	RecordKillStats(Victim, Killer);
	AwardKillXP(Victim, Killer);

	if (const FTrackedHero* Hero = LivingHeroes.Find(Victim))
	{
		const FTrackedHero Dead = *Hero;
		LivingHeroes.Remove(Victim);
		HandleHeroDeath(Victim, Dead.TeamId, Dead.Controller.Get());
	}
	else if (const uint8* TownHallTeam = StandingTownHalls.Find(Victim))
	{
		const uint8 TeamId = *TownHallTeam;
		StandingTownHalls.Remove(Victim);
		if (Outcome.TownHallDestroyed(TeamId))
		{
			UE_LOG(LogHeroRTS, Log, TEXT("Team %d's town hall is razed: its hero no longer respawns"), TeamId);
		}
	}

	CheckForWinner();
}

AHeroRTSPlayerState* AHeroRTSGameMode::ResolveKillerPlayer(AController* Killer)
{
	if (!Killer)
	{
		return nullptr;
	}
	if (AHeroRTSPlayerState* PS = Killer->GetPlayerState<AHeroRTSPlayerState>())
	{
		return PS;
	}
	const AHeroUnit* Unit = Cast<AHeroUnit>(Killer->GetPawn());
	return Unit ? Unit->GetOwningPlayer() : nullptr;
}

void AHeroRTSGameMode::RecordKillStats(AActor* Victim, AController* Killer)
{
	// The victim's side: who lost what, and which team it was on (to skip friendly kills).
	int32 VictimTeam = INDEX_NONE;
	bool bBuilding = false;
	if (const FTrackedHero* Hero = LivingHeroes.Find(Victim))
	{
		VictimTeam = Hero->TeamId;
		if (AHeroRTSPlayerState* Owner = Hero->Controller.IsValid() ? Hero->Controller->GetPlayerState<AHeroRTSPlayerState>() : nullptr)
		{
			Owner->RecordHeroDeath();
		}
	}
	else if (const uint8* TownHallTeam = StandingTownHalls.Find(Victim))
	{
		VictimTeam = *TownHallTeam;
		bBuilding = true;
	}
	else if (const AHeroUnit* Unit = Cast<AHeroUnit>(Victim))
	{
		VictimTeam = Unit->GetTeamId();
		if (AHeroRTSPlayerState* Owner = Unit->GetOwningPlayer())
		{
			Owner->RecordUnitLost();
		}
	}
	else if (const AHeroBuilding* Building = Cast<AHeroBuilding>(Victim))
	{
		VictimTeam = Building->GetTeamId();
		bBuilding = true;
	}
	else if (const AProgressionStandIn* StandIn = Cast<AProgressionStandIn>(Victim))
	{
		VictimTeam = StandIn->GetTeamId();
	}

	// Practice dummies don't count as kills.
	AHeroRTSPlayerState* KillerPlayer = ResolveKillerPlayer(Killer);
	if (KillerPlayer && VictimTeam != KillerPlayer->GetTeamId() && !Victim->IsA<ATargetDummy>())
	{
		KillerPlayer->RecordKill(bBuilding);
	}
}

void AHeroRTSGameMode::AwardKillXP(AActor* Victim, AController* Killer)
{
	// The hero's own kills give full XP. GUESS: kills by the player's army give a share
	// (ArmyKillXPShare), so a hero that leads its army still levels; towers give none, because
	// their shots carry no instigating controller.
	APlayerController* PC = Cast<APlayerController>(Killer);
	AHeroRTSPlayerState* PS = PC ? PC->GetPlayerState<AHeroRTSPlayerState>() : nullptr;
	float Share = 1.f;
	if (!PC && Killer)
	{
		if (const AHeroUnit* Unit = Cast<AHeroUnit>(Killer->GetPawn()))
		{
			PS = Unit->GetOwningPlayer();
			Share = GetDefault<UHeroRTSProgressionSettings>()->ArmyKillXPShare;
		}
	}
	if (!PS || Share <= 0.f || (PC && Victim == PC->GetPawn()))
	{
		return;
	}

	// No XP for killing your own side, where the victim's side is known.
	if (const FTrackedHero* Hero = LivingHeroes.Find(Victim); Hero && Hero->TeamId == PS->GetTeamId())
	{
		return;
	}
	if (const uint8* TownHallTeam = StandingTownHalls.Find(Victim); TownHallTeam && *TownHallTeam == PS->GetTeamId())
	{
		return;
	}
	if (const AProgressionStandIn* StandIn = Cast<AProgressionStandIn>(Victim); StandIn && StandIn->GetTeamId() == PS->GetTeamId())
	{
		return;
	}

	// Dummies are for learning the controls: past a low level they give nothing.
	const int32 DummyMaxLevel = GetDefault<UHeroRTSProgressionSettings>()->TargetDummyMaxHeroLevel;
	if (Victim->IsA<ATargetDummy>() && DummyMaxLevel > 0 && PS->GetHeroLevel() >= DummyMaxLevel)
	{
		return;
	}

	if (UHeroProgressionComponent* Progression = UHeroProgressionComponent::FindOrAdd(PS))
	{
		Progression->AddXP(FMath::RoundToInt(GetXPForKill(Victim) * Share));
	}
}

void AHeroRTSGameMode::HandleHeroDeath(AActor* Hero, uint8 TeamId, AController* HeroController)
{
	const bool bCanRespawn = Outcome.HeroDied(TeamId);
	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	UE_LOG(LogHeroRTS, Log, TEXT("Team %d's hero died (%s)"), TeamId, bCanRespawn ? TEXT("will respawn") : TEXT("no respawn left"));

	if (HeroController)
	{
		// A player's hero: leave the body for a moment, then spawn a fresh hero at the town hall.
		if (HeroController->GetPawn() == Hero)
		{
			HeroController->UnPossess();
		}
		if (IsValid(Hero) && !Hero->IsActorBeingDestroyed())
		{
			Hero->SetLifeSpan(Settings->DeadHeroLifeSpan);
		}
		if (bCanRespawn)
		{
			FTimerHandle Handle;
			const TWeakObjectPtr<AController> WeakController(HeroController);
			GetWorldTimerManager().SetTimer(Handle,
				FTimerDelegate::CreateUObject(this, &AHeroRTSGameMode::RespawnPlayerHero, WeakController, TeamId),
				FMath::Max(Settings->HeroRespawnDelay, 0.1f), false);
		}
	}
	else if (AProgressionStandIn* StandIn = Cast<AProgressionStandIn>(Hero); StandIn && bCanRespawn)
	{
		const TWeakObjectPtr<AProgressionStandIn> WeakStandIn(StandIn);
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, WeakStandIn, TeamId]()
		{
			if (WeakStandIn.IsValid() && !bMatchOver && Outcome.CanRespawn(TeamId))
			{
				WeakStandIn->Revive();
			}
		}), FMath::Max(Settings->HeroRespawnDelay, 0.1f), false);
	}
}

void AHeroRTSGameMode::RespawnPlayerHero(TWeakObjectPtr<AController> HeroController, uint8 TeamId)
{
	AController* Controller = HeroController.Get();
	// The town hall may have fallen while the hero was waiting.
	if (!Controller || bMatchOver || !Outcome.CanRespawn(TeamId) || Controller->GetPawn())
	{
		return;
	}
	FTransform SpawnAt;
	if (FindRespawnTransform(TeamId, SpawnAt))
	{
		RestartPlayerAtTransform(Controller, SpawnAt);
	}
	else
	{
		// No town hall built yet: back to the player start.
		RestartPlayer(Controller);
	}
}

bool AHeroRTSGameMode::FindRespawnTransform(uint8 TeamId, FTransform& OutTransform) const
{
	for (const TPair<TWeakObjectPtr<AActor>, uint8>& Entry : StandingTownHalls)
	{
		const AActor* TownHall = Entry.Key.Get();
		if (TownHall && Entry.Value == TeamId)
		{
			const float Distance = GetDefault<UHeroRTSProgressionSettings>()->RespawnDistanceFromTownHall;
			const FVector Forward = TownHall->GetActorForwardVector().GetSafeNormal2D();
			const FVector Location = TownHall->GetActorLocation() + Forward * Distance + FVector(0.f, 0.f, 100.f);
			OutTransform = FTransform(Forward.Rotation(), Location);
			return true;
		}
	}
	return false;
}

void AHeroRTSGameMode::HandleTrackedActorDestroyed(AActor* DestroyedActor)
{
	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown)
	{
		return;
	}
	// Only does anything if nobody reported the death first.
	if (LivingHeroes.Contains(DestroyedActor) || StandingTownHalls.Contains(DestroyedActor))
	{
		ReportKill(DestroyedActor, nullptr);
	}
}

void AHeroRTSGameMode::CheckForWinner()
{
	const int32 Winner = bMatchOver ? INDEX_NONE : Outcome.GetWinningTeam();
	if (Winner != INDEX_NONE)
	{
		bMatchOver = true;
		UE_LOG(LogHeroRTS, Log, TEXT("Team %d wins"), Winner);
		// The HUD shows the result and the end-of-match stats from here on.
		if (AHeroRTSGameState* GS = GetGameState<AHeroRTSGameState>())
		{
			GS->MarkMatchEnded();
		}
	}
	if (AHeroRTSGameState* GS = GetGameState<AHeroRTSGameState>())
	{
		GS->SetMatchOutcome(Outcome.GetTeams(), bMatchOver ? Outcome.GetWinningTeam() : INDEX_NONE);
	}
}

int32 AHeroRTSGameMode::GetHumanPlayerCount() const
{
	int32 Count = 0;
	if (const AGameStateBase* GS = GameState)
	{
		for (const APlayerState* PS : GS->PlayerArray)
		{
			Count += (PS && !PS->IsABot()) ? 1 : 0;
		}
	}
	return Count;
}

bool AHeroRTSGameMode::RequestPause(APlayerController* Requester, bool bPause)
{
	if (!Requester)
	{
		return false;
	}
	if (!bPause)
	{
		// Anyone may resume.
		const bool bWasPaused = IsPaused();
		ClearPause();
		return bWasPaused && !IsPaused();
	}
	if (IsPaused() || !IsPauseAllowed(GetHumanPlayerCount(), bMatchOver))
	{
		return false;
	}
	return SetPause(Requester);
}

bool AHeroRTSGameMode::RequestRestart(APlayerController* Requester)
{
	UWorld* World = GetWorld();
	if (!Requester || !World || !IsRestartAllowed(GetHumanPlayerCount(), bMatchOver))
	{
		return false;
	}
	UE_LOG(LogHeroRTS, Log, TEXT("%s restarts the match"), *GetNameSafe(Requester));
	ClearPause();
	// Reloads the current map on the server; clients follow (seamless travel is off).
	World->ServerTravel(TEXT("?restart"), /*bAbsolute*/ false);
	return true;
}

void AHeroRTSGameMode::SpawnResourceNodesIfMissing()
{
	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	UWorld* World = GetWorld();
	if (!Settings->bSpawnResourceNodesWhenMissing || !World || TActorIterator<AResourceNode>(World))
	{
		return;
	}

	FVector Origin = FVector::ZeroVector;
	if (TActorIterator<APlayerStart> Start(World); Start)
	{
		Origin = Start->GetActorLocation();
	}
	// X of each offset points at the enemy base, Y to its right.
	FVector Forward = Settings->EnemyBaseOffset.GetSafeNormal2D();
	if (Forward.IsNearlyZero())
	{
		Forward = FVector::ForwardVector;
	}
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);

	FResourceAmount Total;
	for (const FStartingResourceNode& Entry : Settings->StartingResourceNodes)
	{
		FVector At = Origin + Forward * Entry.Offset.X + Right * Entry.Offset.Y;
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 5000), At - FVector(0, 0, 5000), ECC_WorldStatic))
		{
			At.Z = Hit.ImpactPoint.Z + 50.f;
		}
		const FTransform Transform(At);
		AResourceNode* Node = World->SpawnActorDeferred<AResourceNode>(AResourceNode::StaticClass(), Transform, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Node)
		{
			continue;
		}
		Node->SetResourceType(Entry.Type);
		Node->FinishSpawning(Transform);
		if (Entry.Amount > 0)
		{
			Node->SetRemaining(Entry.Amount);
		}
		(Entry.Type == EHeroResource::Wood ? Total.Wood : Total.Stone) += Node->GetRemaining();
	}
	UE_LOG(LogHeroRTS, Log, TEXT("Map has no resource nodes: laid out %d holding %d wood and %d stone"),
		Settings->StartingResourceNodes.Num(), Total.Wood, Total.Stone);
}

void AHeroRTSGameMode::SpawnEnemyCommander(AProgressionStandIn* EnemyTownHall)
{
	UWorld* World = GetWorld();
	if (!World || !EnemyTownHall || TActorIterator<AEnemyCommander>(World))
	{
		return;
	}
	// Something has to make the enemy fight back: defenders at its town hall and attack waves.
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AEnemyCommander* Commander = World->SpawnActor<AEnemyCommander>(AEnemyCommander::StaticClass(), EnemyTownHall->GetActorTransform(), Params))
	{
		Commander->SetTownHall(EnemyTownHall);
	}
}

void AHeroRTSGameMode::SpawnStandInsIfMissing()
{
	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (TActorIterator<AEnemyTownHallStandIn> Placed(World); Placed)
	{
		// The map brought its own enemy base: it still needs someone to command it.
		SpawnEnemyCommander(*Placed);
		return;
	}
	if (!Settings->bSpawnStandInsWhenMissing)
	{
		return;
	}

	FVector Origin = FVector::ZeroVector;
	if (TActorIterator<APlayerStart> Start(World); Start)
	{
		Origin = Start->GetActorLocation();
	}
	const FVector Base = Origin + Settings->EnemyBaseOffset;

	// Puts a stand-in on the ground (or at Base height if there is none). HalfHeight lifts the
	// centred basic shape so it sits on the floor.
	auto SpawnOnGround = [World, &Base](UClass* Class, const FVector& Location, float HalfHeight)
	{
		FVector At(Location.X, Location.Y, Base.Z);
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 5000), At - FVector(0, 0, 5000), ECC_WorldStatic))
		{
			At.Z = Hit.ImpactPoint.Z;
		}
		At.Z += HalfHeight;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		return World->SpawnActor(Class, &At, &FRotator::ZeroRotator, Params);
	};

	const FVector TowardPlayer = (Origin - Base).GetSafeNormal2D();
	AActor* TownHall = SpawnOnGround(AEnemyTownHallStandIn::StaticClass(), Base, 200.f);
	if (TownHall)
	{
		TownHall->SetActorRotation(TowardPlayer.Rotation());
	}
	// A hair above the floor so its swept moves never start inside the ground.
	SpawnOnGround(AEnemyHeroStandIn::StaticClass(), Base + TowardPlayer * 600.f, 102.f);
	for (int32 i = 0; i < Settings->TargetDummyCount; ++i)
	{
		// In a row across the path, a third of the way to the enemy base (out of the enemy hero's reach).
		const FVector Side = FVector::CrossProduct(TowardPlayer, FVector::UpVector);
		const FVector Mid = FMath::Lerp(Origin, Base, 0.35f) + Side * ((i - (Settings->TargetDummyCount - 1) * 0.5f) * 250.f);
		SpawnOnGround(ATargetDummy::StaticClass(), Mid, 90.f);
	}
	SpawnEnemyCommander(Cast<AProgressionStandIn>(TownHall));
	UE_LOG(LogHeroRTS, Log, TEXT("Spawned milestone 1 enemy stand-ins at %s"), *Base.ToString());
}
