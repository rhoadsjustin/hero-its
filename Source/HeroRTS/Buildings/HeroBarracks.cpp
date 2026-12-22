#include "Buildings/HeroBarracks.h"

#include "Engine/World.h"
#include "Game/HeroRTSPlayerState.h"
#include "Gear/HeroGear.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GenericTeamAgentInterface.h"
#include "HeroRTS.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

FCanBarracksTrainUnit AHeroBarracks::CanTrainUnit;

AHeroBarracks::AHeroBarracks()
{
	// Code fallbacks; the tuned numbers live in Config/DefaultGame.ini.
	MaxHealth = 1500.f;
	Cost = FResourceAmount(200, 100);
	FootprintExtent = FVector(400.f, 300.f, 250.f);
	UnitCost = FResourceAmount(50, 20);
}

void AHeroBarracks::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AHeroBarracks, QueuedUnits);
	DOREPLIFETIME(AHeroBarracks, CurrentUnitStartTime);
	DOREPLIFETIME(AHeroBarracks, CurrentUnitTrainSeconds);
}

TSubclassOf<APawn> AHeroBarracks::ResolveUnitClass() const
{
	if (UnitClassOverride)
	{
		return UnitClassOverride;
	}
	return UnitClass.IsNull() ? nullptr : UnitClass.LoadSynchronous();
}

EBarracksTrainResult AHeroBarracks::QueueUnit()
{
	AHeroRTSPlayerState* Player = GetOwningPlayer();
	if (!HasAuthority() || IsDestroyed() || !Player)
	{
		return EBarracksTrainResult::NotAllowed;
	}
	if (!ResolveUnitClass())
	{
		UE_LOG(LogHeroRTS, Warning, TEXT("%s has no UnitClass; set it under [/Script/HeroRTS.HeroBarracks]"), *GetName());
		return EBarracksTrainResult::NoUnitClass;
	}
	if (QueuedUnits >= MaxQueue)
	{
		return EBarracksTrainResult::QueueFull;
	}
	if (CanTrainUnit.IsBound() && !CanTrainUnit.Execute(this, Player))
	{
		return EBarracksTrainResult::ArmyCapReached;
	}
	if (!Player->TrySpend(UnitCost))
	{
		return EBarracksTrainResult::CannotAfford;
	}

	++QueuedUnits;
	StartNextIfIdle();
	return EBarracksTrainResult::Queued;
}

void AHeroBarracks::StartNextIfIdle()
{
	FTimerManager& Timers = GetWorldTimerManager();
	if (QueuedUnits <= 0 || Timers.IsTimerActive(TrainTimer))
	{
		return;
	}
	CurrentUnitStartTime = GetWorld()->GetTimeSeconds();
	CurrentUnitTrainSeconds = FMath::Max(0.01f, TrainSeconds / HeroGear::GetTrainSpeed(GetOwningPlayer()));
	Timers.SetTimer(TrainTimer, this, &ThisClass::OnTrainTimer, CurrentUnitTrainSeconds, false);
}

void AHeroBarracks::OnTrainTimer()
{
	FinishCurrentUnit();
}

float AHeroBarracks::GetTrainProgress() const
{
	if (QueuedUnits <= 0 || CurrentUnitStartTime < 0.f || CurrentUnitTrainSeconds <= 0.f)
	{
		return 0.f;
	}
	return FMath::Clamp((GetWorld()->GetTimeSeconds() - CurrentUnitStartTime) / CurrentUnitTrainSeconds, 0.f, 1.f);
}

FVector AHeroBarracks::GetRallyPoint() const
{
	// GUESS: units step out of the front face (local +X). A player-set rally point comes later.
	return GetActorLocation()
		+ GetActorForwardVector() * (FootprintExtent.X + 150.f)
		- FVector(0.f, 0.f, FootprintExtent.Z);
}

APawn* AHeroBarracks::FinishCurrentUnit()
{
	if (!HasAuthority() || QueuedUnits <= 0)
	{
		return nullptr;
	}
	GetWorldTimerManager().ClearTimer(TrainTimer);
	--QueuedUnits;
	CurrentUnitStartTime = -1.f;

	APawn* Unit = nullptr;
	if (TSubclassOf<APawn> Class = ResolveUnitClass())
	{
		AHeroRTSPlayerState* Player = GetOwningPlayer();
		FActorSpawnParameters Params;
		// Owned by the player's controller so friend-or-foe lookups follow the Owner chain.
		Params.Owner = Player ? Cast<AActor>(Player->GetOwningController()) : nullptr;
		if (!Params.Owner)
		{
			Params.Owner = this;
		}
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

		const FVector Spawn = GetRallyPoint() + FVector(0.f, 0.f, 100.f);
		Unit = GetWorld()->SpawnActor<APawn>(Class, Spawn, GetActorRotation(), Params);
		if (Unit)
		{
			if (!Unit->GetController())
			{
				Unit->SpawnDefaultController();
			}
			// Possession makes the AI controller the unit's Owner, which hides the player in the
			// Owner chain, so the team is written onto the unit and its controller directly.
			const FGenericTeamId Team(GetTeamId());
			if (IGenericTeamAgentInterface* Agent = Cast<IGenericTeamAgentInterface>(Unit))
			{
				Agent->SetGenericTeamId(Team);
			}
			if (IGenericTeamAgentInterface* Agent = Cast<IGenericTeamAgentInterface>(Unit->GetController()))
			{
				Agent->SetGenericTeamId(Team);
			}
			if (Player)
			{
				Player->RecordUnitTrained();
			}
			OnUnitTrained.Broadcast(this, Unit);
		}
	}

	StartNextIfIdle();
	return Unit;
}

void AHeroBarracks::HandleDestroyedOnServer()
{
	GetWorldTimerManager().ClearTimer(TrainTimer);

	// GUESS: units still in the queue are refunded when the barracks falls.
	if (AHeroRTSPlayerState* Player = GetOwningPlayer())
	{
		Player->AddResources(FResourceAmount(UnitCost.Wood * QueuedUnits, UnitCost.Stone * QueuedUnits));
	}
	QueuedUnits = 0;
	CurrentUnitStartTime = -1.f;

	Super::HandleDestroyedOnServer();
}
