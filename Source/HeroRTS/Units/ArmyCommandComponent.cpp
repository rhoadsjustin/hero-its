#include "Units/ArmyCommandComponent.h"

#include "Buildings/HeroBuilding.h"
#include "Economy/HeroWorker.h"
#include "Economy/ResourceNode.h"
#include "Engine/HitResult.h"
#include "EngineUtils.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "HeroRTS.h"
#include "Player/HeroPlayerController.h"
#include "Units/ArmySubsystem.h"
#include "Units/HeroUnit.h"
#include "Units/UnitTeams.h"

UArmyCommandComponent::UArmyCommandComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	// The server RPC needs the component to exist on both ends of the owning connection.
	SetIsReplicatedByDefault(true);
}

AHeroRTSPlayerState* UArmyCommandComponent::GetOwnerPlayerState() const
{
	const AController* Controller = Cast<AController>(GetOwner());
	return Controller ? Controller->GetPlayerState<AHeroRTSPlayerState>() : nullptr;
}

// ---------------------------------------------------------------------------------------------
// Selection (local)
// ---------------------------------------------------------------------------------------------

bool UArmyCommandComponent::IsMine(const AHeroUnit* Unit) const
{
	const AHeroRTSPlayerState* Me = GetOwnerPlayerState();
	return Me && IsValid(Unit) && !Unit->IsDead() && Unit->GetOwningPlayer() == Me;
}

bool UArmyCommandComponent::IsMine(const AHeroWorker* Worker) const
{
	const AHeroRTSPlayerState* Me = GetOwnerPlayerState();
	return Me && IsValid(Worker) && Worker->GetOwningPlayer() == Me;
}

void UArmyCommandComponent::PruneSelection()
{
	Selected.RemoveAll([](const TWeakObjectPtr<AHeroUnit>& Unit) { return !Unit.IsValid() || Unit->IsDead(); });
	SelectedWorkers.RemoveAll([](const TWeakObjectPtr<AHeroWorker>& Worker) { return !Worker.IsValid(); });
}

TArray<AHeroUnit*> UArmyCommandComponent::GetSelectedUnits() const
{
	TArray<AHeroUnit*> Result;
	for (const TWeakObjectPtr<AHeroUnit>& Unit : Selected)
	{
		if (Unit.IsValid() && !Unit->IsDead())
		{
			Result.Add(Unit.Get());
		}
	}
	return Result;
}

TArray<AHeroWorker*> UArmyCommandComponent::GetSelectedWorkers() const
{
	TArray<AHeroWorker*> Result;
	for (const TWeakObjectPtr<AHeroWorker>& Worker : SelectedWorkers)
	{
		if (Worker.IsValid())
		{
			Result.Add(Worker.Get());
		}
	}
	return Result;
}

void UArmyCommandComponent::ClearSelection()
{
	for (const TWeakObjectPtr<AHeroUnit>& Unit : Selected)
	{
		if (Unit.IsValid())
		{
			Unit->SetSelectedVisual(false);
		}
	}
	for (const TWeakObjectPtr<AHeroWorker>& Worker : SelectedWorkers)
	{
		if (Worker.IsValid())
		{
			Worker->SetSelectedVisual(false);
		}
	}
	Selected.Reset();
	SelectedWorkers.Reset();
}

void UArmyCommandComponent::SelectUnits(const TArray<AHeroUnit*>& InUnits, bool bAdditive)
{
	if (!bAdditive)
	{
		ClearSelection();
	}
	for (AHeroUnit* Unit : InUnits)
	{
		if (IsMine(Unit))
		{
			Selected.AddUnique(Unit);
			Unit->SetSelectedVisual(true);
		}
	}
}

void UArmyCommandComponent::SelectWorkers(const TArray<AHeroWorker*>& InWorkers, bool bAdditive)
{
	if (!bAdditive)
	{
		ClearSelection();
	}
	for (AHeroWorker* Worker : InWorkers)
	{
		if (IsMine(Worker))
		{
			SelectedWorkers.AddUnique(Worker);
			Worker->SetSelectedVisual(true);
		}
	}
}

void UArmyCommandComponent::ApplyBoxPriority(const TArray<AHeroUnit*>& Units, TArray<AHeroWorker*>& InOutWorkers)
{
	if (!Units.IsEmpty())
	{
		InOutWorkers.Reset();
	}
}

int32 UArmyCommandComponent::SelectInScreenRect(const FVector2D& CornerA, const FVector2D& CornerB, bool bAdditive)
{
	PruneSelection();
	const APlayerController* PC = Cast<APlayerController>(GetOwner());
	UWorld* World = GetWorld();
	if (!PC || !World)
	{
		return 0;
	}

	const FBox2D Rect(
		FVector2D(FMath::Min(CornerA.X, CornerB.X), FMath::Min(CornerA.Y, CornerB.Y)),
		FVector2D(FMath::Max(CornerA.X, CornerB.X), FMath::Max(CornerA.Y, CornerB.Y)));
	auto IsInside = [PC, &Rect](const AActor* Actor)
	{
		FVector2D Screen;
		return PC->ProjectWorldLocationToScreen(Actor->GetActorLocation(), Screen, /*bPlayerViewportRelative*/ true)
			&& Rect.IsInside(Screen);
	};

	TArray<AHeroUnit*> Units;
	for (TActorIterator<AHeroUnit> It(World); It; ++It)
	{
		if (IsMine(*It) && IsInside(*It))
		{
			Units.Add(*It);
		}
	}
	TArray<AHeroWorker*> Workers;
	for (TActorIterator<AHeroWorker> It(World); It; ++It)
	{
		if (IsMine(*It) && IsInside(*It))
		{
			Workers.Add(*It);
		}
	}
	ApplyBoxPriority(Units, Workers);

	if (!bAdditive)
	{
		ClearSelection();
	}
	SelectUnits(Units, true);
	SelectWorkers(Workers, true);
	return Units.Num() + Workers.Num();
}

int32 UArmyCommandComponent::AddNearGround(const FVector& Centre, float Radius)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}
	const float RadiusSq = FMath::Square(Radius);
	int32 Added = 0;
	for (TActorIterator<AHeroUnit> It(World); It; ++It)
	{
		if (IsMine(*It) && FVector::DistSquared2D(It->GetActorLocation(), Centre) <= RadiusSq && !Selected.Contains(*It))
		{
			SelectUnits({ *It }, true);
			++Added;
		}
	}
	for (TActorIterator<AHeroWorker> It(World); It; ++It)
	{
		if (IsMine(*It) && FVector::DistSquared2D(It->GetActorLocation(), Centre) <= RadiusSq && !SelectedWorkers.Contains(*It))
		{
			SelectWorkers({ *It }, true);
			++Added;
		}
	}
	return Added;
}

void UArmyCommandComponent::ApplyPriorityToSelection()
{
	const TArray<AHeroUnit*> Units = GetSelectedUnits();
	TArray<AHeroWorker*> Workers = GetSelectedWorkers();
	ApplyBoxPriority(Units, Workers);
	if (Workers.Num() == GetSelectedWorkers().Num())
	{
		return;
	}
	for (const TWeakObjectPtr<AHeroWorker>& Worker : SelectedWorkers)
	{
		if (Worker.IsValid())
		{
			Worker->SetSelectedVisual(false);
		}
	}
	SelectedWorkers.Reset();
}

int32 UArmyCommandComponent::SelectWholeArmy()
{
	const UArmySubsystem* Army = GetWorld() ? GetWorld()->GetSubsystem<UArmySubsystem>() : nullptr;
	const AHeroRTSPlayerState* Me = GetOwnerPlayerState();
	TArray<AHeroUnit*> Units;
	if (Army && Me)
	{
		Units = Army->GetUnitsOf(Me);
	}
	else if (UWorld* World = GetWorld())
	{
		// The army subsystem only exists on the server; a client finds its units by owner.
		for (TActorIterator<AHeroUnit> It(World); It; ++It)
		{
			Units.Add(*It);
		}
	}
	SelectUnits(Units, false);
	return GetSelectedUnits().Num();
}

int32 UArmyCommandComponent::SelectIdleWorkers()
{
	TArray<AHeroWorker*> Idle;
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AHeroWorker> It(World); It; ++It)
		{
			if (It->GetWorkerState() == EWorkerState::Idle && IsMine(*It))
			{
				Idle.Add(*It);
			}
		}
	}
	if (Idle.IsEmpty())
	{
		return 0;
	}
	SelectWorkers(Idle, false);
	return Idle.Num();
}

bool UArmyCommandComponent::HandleSelectClick(const FHitResult& Hit, bool bAdditive)
{
	PruneSelection();

	AHeroUnit* Unit = Cast<AHeroUnit>(Hit.GetActor());
	AHeroWorker* Worker = Cast<AHeroWorker>(Hit.GetActor());
	if (IsMine(Unit))
	{
		if (bAdditive && Selected.Contains(Unit))
		{
			Selected.Remove(Unit);
			Unit->SetSelectedVisual(false);
			return true;
		}
		SelectUnits({ Unit }, bAdditive);
		return true;
	}
	if (IsMine(Worker))
	{
		if (bAdditive && SelectedWorkers.Contains(Worker))
		{
			SelectedWorkers.Remove(Worker);
			Worker->SetSelectedVisual(false);
			return true;
		}
		SelectWorkers({ Worker }, bAdditive);
		return true;
	}

	if (!bAdditive)
	{
		ClearSelection();
	}
	return false;
}

bool UArmyCommandComponent::HandleOrderClick(const FHitResult& Hit)
{
	PruneSelection();
	TArray<AHeroUnit*> Units = GetSelectedUnits();
	TArray<AHeroWorker*> Workers = GetSelectedWorkers();
	if (Units.IsEmpty() && Workers.IsEmpty())
	{
		return false;
	}
	ServerIssueOrder(Units, Workers, Hit.ImpactPoint, Hit.GetActor());
	return true;
}

// ---------------------------------------------------------------------------------------------
// Orders (server)
// ---------------------------------------------------------------------------------------------

void UArmyCommandComponent::ServerIssueOrder_Implementation(const TArray<AHeroUnit*>& InUnits,
	const TArray<AHeroWorker*>& InWorkers, FVector_NetQuantize Location, AActor* Target)
{
	// The server owns the rules: only players in command view give orders.
	const AHeroPlayerController* PC = Cast<AHeroPlayerController>(GetOwner());
	if (!PC || !PC->IsInCommandView())
	{
		return;
	}

	const int32 Taken = InUnits.IsEmpty() ? 0 : ExecuteOrder(GetOwnerPlayerState(), InUnits, Location, Target, FormationSpacing);
	const int32 WorkersTaken = InWorkers.IsEmpty() ? 0
		: ExecuteWorkerOrder(GetOwnerPlayerState(), InWorkers, Location, Target, FormationSpacing);
	UE_LOG(LogHeroRTS, Verbose, TEXT("%s ordered %d units and %d workers at %s (target %s)"),
		*PC->GetName(), Taken, WorkersTaken, *Location.ToCompactString(), *GetNameSafe(Target));
}

void UArmyCommandComponent::FilterCommandableUnits(TArray<AHeroUnit*>& InOutUnits, const AHeroRTSPlayerState* Player)
{
	InOutUnits.RemoveAll([Player](const AHeroUnit* Unit)
	{
		return !Player || !IsValid(Unit) || Unit->IsDead() || Unit->GetOwningPlayer() != Player;
	});
	// A client could list the same unit twice; give each one order.
	TSet<AHeroUnit*> Seen;
	InOutUnits.RemoveAll([&Seen](AHeroUnit* Unit)
	{
		bool bAlready = false;
		Seen.Add(Unit, &bAlready);
		return bAlready;
	});
}

void UArmyCommandComponent::FilterCommandableWorkers(TArray<AHeroWorker*>& InOutWorkers, const AHeroRTSPlayerState* Player)
{
	InOutWorkers.RemoveAll([Player](const AHeroWorker* Worker)
	{
		return !Player || !IsValid(Worker) || Worker->GetOwningPlayer() != Player;
	});
	TSet<AHeroWorker*> Seen;
	InOutWorkers.RemoveAll([&Seen](AHeroWorker* Worker)
	{
		bool bAlready = false;
		Seen.Add(Worker, &bAlready);
		return bAlready;
	});
}

int32 UArmyCommandComponent::ExecuteWorkerOrder(const AHeroRTSPlayerState* Player, const TArray<AHeroWorker*>& InWorkers,
	const FVector& Location, AActor* Target, float Spacing)
{
	TArray<AHeroWorker*> Workers = InWorkers;
	FilterCommandableWorkers(Workers, Player);
	if (Workers.IsEmpty())
	{
		return 0;
	}

	// A damaged building of their own: repair it.
	if (AHeroBuilding* Building = Cast<AHeroBuilding>(Target); IsValid(Building) && Building->NeedsRepair())
	{
		int32 Repairing = 0;
		for (AHeroWorker* Worker : Workers)
		{
			Repairing += Worker->OrderRepair(Building) ? 1 : 0;
		}
		if (Repairing > 0)
		{
			return Repairing;
		}
	}

	AResourceNode* Node = Cast<AResourceNode>(Target);
	if (IsValid(Node) && !Node->IsDepleted())
	{
		for (AHeroWorker* Worker : Workers)
		{
			Worker->OrderGather(Node);
		}
		return Workers.Num();
	}

	const TArray<FVector> Offsets = ComputeFormationOffsets(Workers.Num(), Spacing);
	for (int32 i = 0; i < Workers.Num(); ++i)
	{
		Workers[i]->OrderMoveTo(Location + Offsets[i]);
	}
	return Workers.Num();
}

int32 UArmyCommandComponent::ExecuteOrder(const AHeroRTSPlayerState* Player, const TArray<AHeroUnit*>& InUnits,
	const FVector& Location, AActor* Target, float Spacing)
{
	TArray<AHeroUnit*> Units = InUnits;
	FilterCommandableUnits(Units, Player);
	if (Units.IsEmpty())
	{
		return 0;
	}

	const uint8 Team = Player->GetTeamId();
	const bool bAttack = Target && AHeroUnit::IsAliveTarget(Target)
		&& HeroRTSTeams::CanAttack(Team, Target);
	if (bAttack)
	{
		int32 Taken = 0;
		for (AHeroUnit* Unit : Units)
		{
			Taken += Unit->OrderAttack(Target) ? 1 : 0;
		}
		if (Taken > 0)
		{
			return Taken;
		}
	}

	// Move: spread the group around the clicked point, facing nothing in particular.
	const TArray<FVector> Offsets = ComputeFormationOffsets(Units.Num(), Spacing);
	int32 Taken = 0;
	for (int32 i = 0; i < Units.Num(); ++i)
	{
		Taken += Units[i]->OrderMove(Location + Offsets[i]) ? 1 : 0;
	}
	return Taken;
}

TArray<FVector> UArmyCommandComponent::ComputeFormationOffsets(int32 Count, float Spacing)
{
	TArray<FVector> Offsets;
	if (Count <= 0)
	{
		return Offsets;
	}
	const int32 Columns = FMath::CeilToInt(FMath::Sqrt(static_cast<float>(Count)));
	const int32 Rows = FMath::DivideAndRoundUp(Count, Columns);
	Offsets.Reserve(Count);
	for (int32 i = 0; i < Count; ++i)
	{
		const int32 Row = i / Columns;
		const int32 Col = i % Columns;
		// Centre each row on the click, including a short last row.
		const int32 InRow = (Row == Rows - 1) ? Count - Row * Columns : Columns;
		const float X = (Row - (Rows - 1) * 0.5f) * Spacing;
		const float Y = (Col - (InRow - 1) * 0.5f) * Spacing;
		Offsets.Add(FVector(X, Y, 0.f));
	}
	return Offsets;
}
