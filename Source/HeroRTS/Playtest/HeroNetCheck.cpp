#include "Playtest/HeroNetCheck.h"

#include "Buildings/BuildingPlacementComponent.h"
#include "Buildings/HeroTownHall.h"
#include "Economy/HeroWorker.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/HeroRTSGameState.h"
#include "Game/HeroRTSPlayerState.h"
#include "Abilities/WarlordCombatSettings.h"
#include "Gear/GearCache.h"
#include "Gear/HeroGear.h"
#include "Hero/HeroCharacter.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformTime.h"
#include "HeroRTS.h"
#include "Misc/CommandLine.h"
#include "Player/HeroPlayerController.h"

#if !UE_BUILD_SHIPPING

namespace HeroNetCheck
{
	enum EClientStep : int32
	{
		Connect,
		Opponents,
		Resources,
		CommandView,
		PlaceTownHall,
		TrainWorker,
		MoveHero,
		PauseRefused,
		Gear,
		Done
	};

	const TCHAR* StepName(int32 Step)
	{
		static const TCHAR* Names[] = { TEXT("Connect"), TEXT("Opponents"), TEXT("Resources"), TEXT("CommandView"), TEXT("PlaceTownHall"),
			TEXT("TrainWorker"), TEXT("MoveHero"), TEXT("PauseRefused"), TEXT("Gear"), TEXT("Done") };
		return Step >= 0 && Step <= Done ? Names[Step] : TEXT("?");
	}

	int32 CountTownHalls(UWorld* World, const AHeroRTSPlayerState* Owner)
	{
		int32 Count = 0;
		for (TActorIterator<AHeroTownHall> It(World); It; ++It)
		{
			Count += (!It->IsDestroyed() && (!Owner || It->GetOwningPlayer() == Owner)) ? 1 : 0;
		}
		return Count;
	}

	int32 CountWorkers(UWorld* World, uint8 Team)
	{
		int32 Count = 0;
		for (TActorIterator<AHeroWorker> It(World); It; ++It)
		{
			Count += It->GetTeamId() == Team ? 1 : 0;
		}
		return Count;
	}
}

AHeroNetCheckBot::AHeroNetCheckBot()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
}

void AHeroNetCheckBot::BeginPlay()
{
	Super::BeginPlay();
	StartTime = WallTime();
	StepStart = StartTime;
	FParse::Value(FCommandLine::Get(), TEXT("HeroNetCheckStepTimeout="), StepTimeout);
	Log(TEXT("START"), FString::Printf(TEXT("%s"), GetNetMode() == NM_Client ? TEXT("client") : TEXT("host")));
}

float AHeroNetCheckBot::WallTime() const
{
	// Real time, so steps time out even while the game is paused.
	return static_cast<float>(FPlatformTime::Seconds());
}

void AHeroNetCheckBot::Log(const TCHAR* Kind, const FString& Line) const
{
	UE_LOG(LogHeroRTS, Display, TEXT("NETCHECK|%s|%.1f|%s"), Kind, WallTime() - StartTime, *Line);
}

void AHeroNetCheckBot::Press(const FKey& Key)
{
	if (PC)
	{
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
	}
}

void AHeroNetCheckBot::Release(const FKey& Key)
{
	if (PC)
	{
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
	}
}

void AHeroNetCheckBot::Pass(const FString& Details)
{
	Log(TEXT("STEP"), FString::Printf(TEXT("%s|PASS|%s"), HeroNetCheck::StepName(Step), *Details));
	++Step;
	StepStart = WallTime();
	Attempts = 0;
	LastAttempt = -100.f;
	bKeyHeld = false;
}

void AHeroNetCheckBot::Fail(const FString& Details)
{
	++Failures;
	Log(TEXT("STEP"), FString::Printf(TEXT("%s|FAIL|%s"), HeroNetCheck::StepName(Step), *Details));
	// A missing connection makes every later step meaningless.
	if (Step == HeroNetCheck::Connect)
	{
		Step = HeroNetCheck::Done;
		Finish();
		return;
	}
	++Step;
	StepStart = WallTime();
	Attempts = 0;
	LastAttempt = -100.f;
	bKeyHeld = false;
}

void AHeroNetCheckBot::Finish()
{
	if (bDone)
	{
		return;
	}
	bDone = true;
	Log(TEXT("RESULT"), FString::Printf(TEXT("%s|failures=%d"), Failures == 0 ? TEXT("PASS") : TEXT("FAIL"), Failures));
	FPlatformMisc::RequestExit(false, TEXT("HeroNetCheck finished"));
}

void AHeroNetCheckBot::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDone)
	{
		return;
	}
	if (!PC)
	{
		PC = Cast<AHeroPlayerController>(GetWorld()->GetFirstPlayerController());
	}
	if (PC && !PS)
	{
		PS = PC->GetPlayerState<AHeroRTSPlayerState>();
	}
	if (GetNetMode() == NM_Client)
	{
		TickClient(DeltaSeconds);
	}
	else
	{
		TickHost(DeltaSeconds);
	}
}

void AHeroNetCheckBot::TickClient(float DeltaSeconds)
{
	using namespace HeroNetCheck;
	UWorld* World = GetWorld();
	const float InStep = WallTime() - StepStart;
	const bool bTimedOut = InStep > StepTimeout;

	switch (Step)
	{
	case Connect:
	{
		const AHeroRTSGameState* GS = World->GetGameState<AHeroRTSGameState>();
		if (PC && PS && PC->GetPawn() && GS && GS->PlayerArray.Num() >= 2)
		{
			FString Teams;
			for (const APlayerState* Other : GS->PlayerArray)
			{
				if (const AHeroRTSPlayerState* HeroPS = Cast<AHeroRTSPlayerState>(Other))
				{
					Teams += FString::Printf(TEXT("%s%s=team%d"), Teams.IsEmpty() ? TEXT("") : TEXT(","),
						HeroPS == PS ? TEXT("me") : TEXT("host"), HeroPS->GetTeamId());
				}
			}
			Pass(FString::Printf(TEXT("hero=%s players=%d %s"), *GetNameSafe(PC->GetPawn()), GS->PlayerArray.Num(), *Teams));
		}
		else if (bTimedOut)
		{
			Fail(FString::Printf(TEXT("pc=%d ps=%d hero=%d players=%d"), PC != nullptr, PS != nullptr,
				PC && PC->GetPawn(), GS ? GS->PlayerArray.Num() : -1));
		}
		break;
	}

	case Opponents:
	{
		// Decided: people play against each other, so the host must be on another team, and my
		// hero should start at my own base, away from the host's.
		const AHeroRTSGameState* GS = World->GetGameState<AHeroRTSGameState>();
		const AHeroRTSPlayerState* Host = nullptr;
		for (const APlayerState* Other : GS->PlayerArray)
		{
			if (Other != PS && Cast<AHeroRTSPlayerState>(Other))
			{
				Host = Cast<AHeroRTSPlayerState>(Other);
			}
		}
		const APawn* HostHero = Host ? Host->GetPawn() : nullptr;
		const float Apart = HostHero ? FVector::Dist2D(HostHero->GetActorLocation(), PC->GetPawn()->GetActorLocation()) : -1.f;
		if (Host && Host->GetTeamId() != PS->GetTeamId() && Apart > 2000.f)
		{
			Pass(FString::Printf(TEXT("me team%d, host team%d, heroes %.0f cm apart"), PS->GetTeamId(), Host->GetTeamId(), Apart));
		}
		else if (bTimedOut)
		{
			Fail(FString::Printf(TEXT("me team%d, host team%d, heroes %.0f cm apart"), PS->GetTeamId(),
				Host ? Host->GetTeamId() : -1, Apart));
		}
		break;
	}

	case Resources:
		if (PS->GetResources().Wood > 0 || PS->GetResources().Stone > 0)
		{
			Pass(FString::Printf(TEXT("wood=%d stone=%d"), PS->GetResources().Wood, PS->GetResources().Stone));
		}
		else if (bTimedOut)
		{
			Fail(TEXT("no starting resources replicated"));
		}
		break;

	case CommandView:
		// One press: a second one before the reply arrives would toggle straight back.
		if (Attempts == 0)
		{
			Press(EKeys::Tab);
			bKeyHeld = true;
			Attempts = 1;
		}
		else if (bKeyHeld)
		{
			Release(EKeys::Tab);
			bKeyHeld = false;
		}
		if (PC->IsInCommandView())
		{
			// Wait a moment and check it stays (a double toggle would flip it back).
			if (LastAttempt < 0.f)
			{
				LastAttempt = InStep;
			}
			else if (InStep - LastAttempt > 1.f)
			{
				Pass(FString::Printf(TEXT("Tab -> server -> replicated view mode in %.2f s"), LastAttempt));
			}
		}
		else if (bTimedOut)
		{
			Fail(TEXT("view mode never changed"));
		}
		break;

	case PlaceTownHall:
	{
		if (CountTownHalls(World, PS) > 0)
		{
			Pass(FString::Printf(TEXT("after %d request(s); wood=%d stone=%d"), Attempts, PS->GetResources().Wood, PS->GetResources().Stone));
			break;
		}
		if (bTimedOut)
		{
			Fail(FString::Printf(TEXT("%d placement requests, no town hall of mine replicated"), Attempts));
			break;
		}
		UBuildingPlacementComponent* Placement = PC->FindComponentByClass<UBuildingPlacementComponent>();
		if (Placement && InStep - LastAttempt > 1.5f && PC->GetPawn())
		{
			// Try spots around the hero, away from where the host stands.
			static const FVector2D Offsets[] = { {-900, 900}, {-900, -900}, {900, 900}, {-1400, 0}, {0, 1400}, {0, -1400}, {1400, 0} };
			const FVector2D O = Offsets[Attempts % UE_ARRAY_COUNT(Offsets)];
			const FVector Hero = PC->GetPawn()->GetActorLocation();
			FHitResult Hit;
			const FVector At(Hero.X + O.X, Hero.Y + O.Y, Hero.Z);
			FVector Ground = At - FVector(0, 0, 90.f);
			if (World->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 2000), At - FVector(0, 0, 5000), ECC_Visibility))
			{
				Ground = Hit.ImpactPoint;
			}
			Placement->RequestPlaceAt(0, Ground, 0.f);
			++Attempts;
			LastAttempt = InStep;
		}
		break;
	}

	case TrainWorker:
	{
		// Let the town hall's starting workers arrive first, then press V once.
		if (InStep < 2.f)
		{
			break;
		}
		if (Attempts == 0)
		{
			WorkersBefore = CountWorkers(World, PS->GetTeamId());
			Press(EKeys::V);
			bKeyHeld = true;
			Attempts = 1;
			break;
		}
		if (bKeyHeld)
		{
			Release(EKeys::V);
			bKeyHeld = false;
		}
		const int32 Now = CountWorkers(World, PS->GetTeamId());
		if (Now > WorkersBefore)
		{
			Pass(FString::Printf(TEXT("workers %d -> %d"), WorkersBefore, Now));
		}
		else if (bTimedOut)
		{
			Fail(FString::Printf(TEXT("workers stayed at %d (resources wood=%d stone=%d)"), Now, PS->GetResources().Wood, PS->GetResources().Stone));
		}
		break;
	}

	case MoveHero:
	{
		APawn* Hero = PC->GetPawn();
		if (!Hero)
		{
			if (bTimedOut)
			{
				Fail(TEXT("no hero"));
			}
			break;
		}
		if (PC->IsInCommandView())
		{
			// Back to third person first.
			if (Attempts == 0 || (bKeyHeld && Attempts == 1))
			{
				bKeyHeld ? Release(EKeys::Tab) : Press(EKeys::Tab);
				bKeyHeld = !bKeyHeld;
				Attempts = 1;
			}
			if (bTimedOut)
			{
				Fail(TEXT("could not leave command view"));
			}
			break;
		}
		if (bKeyHeld && Attempts == 1)
		{
			Release(EKeys::Tab);
			bKeyHeld = false;
		}
		if (Attempts < 2)
		{
			HeroStart = Hero->GetActorLocation();
			Press(EKeys::W);
			bKeyHeld = true;
			Attempts = 2;
			LastAttempt = InStep;
		}
		else if (Attempts == 2 && InStep - LastAttempt > 1.5f)
		{
			Release(EKeys::W);
			bKeyHeld = false;
			Attempts = 3;
			LastAttempt = InStep;
		}
		else if (Attempts == 3 && InStep - LastAttempt > 0.5f)
		{
			const float Moved = FVector::Dist2D(HeroStart, Hero->GetActorLocation());
			Moved > 100.f ? Pass(FString::Printf(TEXT("held W 1.5 s, hero moved %.0f cm"), Moved))
				: Fail(FString::Printf(TEXT("held W 1.5 s, hero moved only %.0f cm"), Moved));
		}
		break;
	}

	case PauseRefused:
		if (Attempts == 0)
		{
			Press(EKeys::P);
			bKeyHeld = true;
			Attempts = 1;
			LastAttempt = InStep;
		}
		else if (bKeyHeld)
		{
			Release(EKeys::P);
			bKeyHeld = false;
		}
		else if (InStep - LastAttempt > 2.f)
		{
			if (PC->IsPaused())
			{
				PC->ServerRequestPause(false);
				Fail(TEXT("a client paused a two-player match"));
			}
			else
			{
				Pass(TEXT("P refused with two players"));
			}
		}
		break;

	case Gear:
	{
		// The host handed this player a Bearhide Cloak (see TickHost): it and the health it gives
		// must arrive here, and the map's chests must be visible.
		const AHeroCharacter* Hero = PC->GetPawn<AHeroCharacter>();
		const float WantHealth = UWarlordCombatSettings::Get().MaxHealth + UHeroGearSettings::Get().CloakBonusHealth;
		int32 Chests = 0;
		for (TActorIterator<AGearCache> It(World); It; ++It) { ++Chests; }
		const FString Seen = FString::Printf(TEXT("cloak=%s max_health=%.0f chests=%d"),
			PS->HasGear(EHeroGear::BearhideCloak) ? TEXT("yes") : TEXT("no"), Hero ? Hero->GetMaxHealth() : -1.f, Chests);
		if (PS->HasGear(EHeroGear::BearhideCloak) && PS->GetLastGear() == EHeroGear::BearhideCloak
			&& Hero && FMath::IsNearlyEqual(Hero->GetMaxHealth(), WantHealth) && Chests > 0)
		{
			Pass(Seen);
		}
		else if (bTimedOut)
		{
			Fail(Seen);
		}
		break;
	}

	default:
		Finish();
		break;
	}
}

void AHeroNetCheckBot::TickHost(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	const AHeroRTSGameState* GS = World->GetGameState<AHeroRTSGameState>();
	const int32 Players = GS ? GS->PlayerArray.Num() : 0;
	if (Players > MaxPlayersSeen)
	{
		MaxPlayersSeen = Players;
		FString Teams;
		for (const APlayerState* Other : GS->PlayerArray)
		{
			if (const AHeroRTSPlayerState* HeroPS = Cast<AHeroRTSPlayerState>(Other))
			{
				const AController* Owner = Cast<AController>(HeroPS->GetOwner());
				Teams += FString::Printf(TEXT(" %s(team%d,hero=%s)"), HeroPS == PS ? TEXT("host") : TEXT("client"),
					HeroPS->GetTeamId(), Owner && Owner->GetPawn() ? TEXT("yes") : TEXT("no"));
			}
		}
		Log(TEXT("HOST"), FString::Printf(TEXT("players=%d%s"), Players, *Teams));
	}
	if (!bSawClientTownHall)
	{
		for (TActorIterator<AHeroTownHall> It(World); It; ++It)
		{
			if (It->GetOwningPlayer() && It->GetOwningPlayer() != PS)
			{
				bSawClientTownHall = true;
				Log(TEXT("HOST"), FString::Printf(TEXT("client town hall placed on the server, team%d"), It->GetTeamId()));
				// For the client's Gear step: hand it a piece without the walk to a chest.
				It->GetOwningPlayer()->GrantGear(EHeroGear::BearhideCloak);
				Log(TEXT("HOST"), TEXT("SCAFFOLD: gave the client a Bearhide Cloak"));
			}
		}
	}
	// Leave once the client has come and gone, or nobody joined in time.
	if (MaxPlayersSeen >= 2 && Players < 2 && ClientGoneAt < 0.f)
	{
		ClientGoneAt = WallTime();
		Log(TEXT("HOST"), TEXT("client left"));
	}
	const bool bClientDone = ClientGoneAt >= 0.f && WallTime() - ClientGoneAt > 1.f;
	const bool bNobody = MaxPlayersSeen < 2 && WallTime() - StartTime > 180.f;
	if (bClientDone || bNobody || WallTime() - StartTime > 600.f)
	{
		bDone = true;
		Log(TEXT("RESULT"), FString::Printf(TEXT("%s|max_players=%d client_town_hall=%s"),
			MaxPlayersSeen >= 2 ? TEXT("HOSTED") : TEXT("NO_CLIENT"), MaxPlayersSeen, bSawClientTownHall ? TEXT("yes") : TEXT("no")));
		FPlatformMisc::RequestExit(false, TEXT("HeroNetCheck host finished"));
	}
}

bool UHeroNetCheckSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return FParse::Param(FCommandLine::Get(), TEXT("HeroNetCheck"));
}

void UHeroNetCheckSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.IsGameWorld())
	{
		// Local on both ends: the actor doesn't replicate.
		InWorld.SpawnActor<AHeroNetCheckBot>();
	}
}

#else

AHeroNetCheckBot::AHeroNetCheckBot() {}
void AHeroNetCheckBot::Tick(float DeltaSeconds) { Super::Tick(DeltaSeconds); }
void AHeroNetCheckBot::BeginPlay() { Super::BeginPlay(); }
bool UHeroNetCheckSubsystem::ShouldCreateSubsystem(UObject* Outer) const { return false; }
void UHeroNetCheckSubsystem::OnWorldBeginPlay(UWorld& InWorld) { Super::OnWorldBeginPlay(InWorld); }

#endif
