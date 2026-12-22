#include "Buildings/HeroTownHall.h"

#include "Economy/HeroWorker.h"
#include "Economy/ResourceDropOffComponent.h"
#include "Economy/ResourceNode.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Game/HeroRTSGameMode.h"
#include "Game/HeroRTSPlayerState.h"
#include "Gear/HeroGear.h"
#include "HeroRTS.h"
#include "Net/UnrealNetwork.h"
#include "Progression/HeroRTSProgressionSettings.h"
#include "TimerManager.h"

FOnHeroBuildingEvent AHeroTownHall::OnAnyTownHallReady;

AHeroTownHall::AHeroTownHall()
{
	// Code fallbacks; the tuned numbers live in Config/DefaultGame.ini.
	MaxHealth = 3000.f;
	Cost = FResourceAmount(400, 300);
	FootprintExtent = FVector(500.f, 500.f, 350.f);
	WorkerCost = FResourceAmount(50, 0);

	DropOff = CreateDefaultSubobject<UResourceDropOffComponent>(TEXT("DropOff"));
}

AHeroTownHall* AHeroTownHall::FindTownHallForTeam(const UWorld* World, uint8 InTeamId)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AHeroTownHall> It(const_cast<UWorld*>(World)); It; ++It)
	{
		if (IsValid(*It) && !It->IsDestroyed() && It->GetTeamId() == InTeamId)
		{
			return *It;
		}
	}
	return nullptr;
}

FVector AHeroTownHall::GetDropOffLocation() const
{
	// GUESS: the front face (local +X), just outside the walls, at ground level.
	const FVector Front = GetActorForwardVector() * (FootprintExtent.X + 100.f);
	return GetActorLocation() + Front - FVector(0.f, 0.f, FootprintExtent.Z);
}

void AHeroTownHall::BeginPlay()
{
	Super::BeginPlay();

	// The team is set by placement (or in the level) before BeginPlay.
	DropOff->SetTeamId(GetTeamId());

	// GUESS: buildings finish instantly in milestone 1, so "placed" means "finished".
	if (HasAuthority() && !IsDestroyed())
	{
		// A player's first town hall comes with a starting crew, so the economy can begin.
		if (GetOwningPlayer() && CountWorkers(GetWorld(), GetTeamId()) == 0)
		{
			const int32 Starting = GetDefault<UHeroRTSProgressionSettings>()->StartingWorkers;
			for (int32 i = 0; i < Starting; ++i)
			{
				SpawnWorker();
			}
		}
		OnAnyTownHallReady.Broadcast(this);
		// The hero respawns here while it stands.
		if (AHeroRTSGameMode* GameMode = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
		{
			GameMode->RegisterTownHall(this, GetTeamId());
		}
	}
}

void AHeroTownHall::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AHeroTownHall, QueuedWorkers);
	DOREPLIFETIME(AHeroTownHall, CurrentWorkerStartTime);
	DOREPLIFETIME(AHeroTownHall, CurrentWorkerTrainSeconds);
}

int32 AHeroTownHall::CountWorkers(const UWorld* World, uint8 InTeamId)
{
	int32 Count = 0;
	if (World)
	{
		for (TActorIterator<AHeroWorker> It(const_cast<UWorld*>(World)); It; ++It)
		{
			Count += (IsValid(*It) && !It->IsActorBeingDestroyed() && It->GetTeamId() == InTeamId) ? 1 : 0;
		}
	}
	return Count;
}

EBarracksTrainResult AHeroTownHall::QueueWorker()
{
	AHeroRTSPlayerState* Player = GetOwningPlayer();
	if (!HasAuthority() || IsDestroyed() || !Player)
	{
		return EBarracksTrainResult::NotAllowed;
	}
	if (QueuedWorkers >= MaxWorkerQueue)
	{
		return EBarracksTrainResult::QueueFull;
	}
	if (CountWorkers(GetWorld(), GetTeamId()) + QueuedWorkers >= MaxWorkers)
	{
		return EBarracksTrainResult::ArmyCapReached;
	}
	if (!Player->TrySpend(WorkerCost))
	{
		return EBarracksTrainResult::CannotAfford;
	}
	++QueuedWorkers;
	StartNextWorkerIfIdle();
	return EBarracksTrainResult::Queued;
}

void AHeroTownHall::StartNextWorkerIfIdle()
{
	FTimerManager& Timers = GetWorldTimerManager();
	if (QueuedWorkers <= 0 || Timers.IsTimerActive(WorkerTimer))
	{
		return;
	}
	CurrentWorkerStartTime = GetWorld()->GetTimeSeconds();
	CurrentWorkerTrainSeconds = FMath::Max(0.01f, WorkerTrainSeconds / HeroGear::GetTrainSpeed(GetOwningPlayer()));
	Timers.SetTimer(WorkerTimer, this, &ThisClass::OnWorkerTimer, CurrentWorkerTrainSeconds, false);
}

void AHeroTownHall::OnWorkerTimer()
{
	FinishCurrentWorker();
}

float AHeroTownHall::GetWorkerTrainProgress() const
{
	if (QueuedWorkers <= 0 || CurrentWorkerStartTime < 0.f || CurrentWorkerTrainSeconds <= 0.f)
	{
		return 0.f;
	}
	return FMath::Clamp((GetWorld()->GetTimeSeconds() - CurrentWorkerStartTime) / CurrentWorkerTrainSeconds, 0.f, 1.f);
}

AHeroWorker* AHeroTownHall::FinishCurrentWorker()
{
	if (!HasAuthority() || QueuedWorkers <= 0)
	{
		return nullptr;
	}
	GetWorldTimerManager().ClearTimer(WorkerTimer);
	--QueuedWorkers;
	CurrentWorkerStartTime = -1.f;
	AHeroWorker* Worker = SpawnWorker();
	StartNextWorkerIfIdle();
	return Worker;
}

AHeroWorker* AHeroTownHall::SpawnWorker()
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World || IsDestroyed())
	{
		return nullptr;
	}

	// GUESS: send it to whichever resource has fewer of the team's workers (wood on a tie).
	int32 OnWood = 0;
	int32 OnStone = 0;
	for (TActorIterator<AHeroWorker> It(World); It; ++It)
	{
		if (It->GetTeamId() == GetTeamId())
		{
			(It->GetWorkingResource() == EHeroResource::Stone ? OnStone : OnWood)++;
		}
	}
	const EHeroResource Want = OnStone < OnWood ? EHeroResource::Stone : EHeroResource::Wood;
	AResourceNode* Node = AResourceNode::FindNearest(World, GetActorLocation(), Want, false, UE_BIG_NUMBER);
	if (!Node)
	{
		Node = AResourceNode::FindNearest(World, GetActorLocation(), Want, true, UE_BIG_NUMBER);
	}

	// Step out on the side facing the node, so the first trip doesn't run into the town hall's
	// own walls; spread along that side so workers don't stack.
	FVector Out = Node ? (Node->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() : GetActorForwardVector();
	if (Out.IsNearlyZero())
	{
		Out = GetActorForwardVector();
	}
	const FVector Side = FVector::CrossProduct(Out, FVector::UpVector);
	const float Offset = (((OnWood + OnStone) % 5) - 2) * 120.f;
	const float Reach = FMath::Max(FootprintExtent.X, FootprintExtent.Y) + 150.f;
	const FVector At = GetActorLocation() + Out * Reach + Side * Offset
		- FVector(0.f, 0.f, FootprintExtent.Z) + FVector(0.f, 0.f, 100.f);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AHeroWorker* Worker = World->SpawnActor<AHeroWorker>(AHeroWorker::StaticClass(), At, Out.Rotation(), Params);
	if (!Worker)
	{
		return nullptr;
	}
	if (AHeroRTSPlayerState* Player = GetOwningPlayer())
	{
		Worker->SetOwningPlayer(Player);
	}
	if (Node)
	{
		Worker->OrderGather(Node);
	}
	UE_LOG(LogHeroRTS, Log, TEXT("%s: worker %s out, sent to %s"), *GetName(), *Worker->GetName(), *GetNameSafe(Node));
	return Worker;
}

void AHeroTownHall::HandleDestroyedOnServer()
{
	GetWorldTimerManager().ClearTimer(WorkerTimer);
	// GUESS: workers still in the queue are refunded when the town hall falls (as the barracks does).
	if (AHeroRTSPlayerState* Player = GetOwningPlayer())
	{
		Player->AddResources(FResourceAmount(WorkerCost.Wood * QueuedWorkers, WorkerCost.Stone * QueuedWorkers));
	}
	QueuedWorkers = 0;
	CurrentWorkerStartTime = -1.f;

	Super::HandleDestroyedOnServer();
	// A razed town hall takes no more deliveries; workers look for another or wait.
	DropOff->SetAcceptsDeliveries(false);
}
