#include "Units/ArmyCommandComponent.h"

#include "Engine/HitResult.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "HeroRTS.h"
#include "Player/HeroPlayerController.h"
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

void UArmyCommandComponent::PruneSelection()
{
	Selected.RemoveAll([](const TWeakObjectPtr<AHeroUnit>& Unit) { return !Unit.IsValid() || Unit->IsDead(); });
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

void UArmyCommandComponent::ClearSelection()
{
	for (const TWeakObjectPtr<AHeroUnit>& Unit : Selected)
	{
		if (Unit.IsValid())
		{
			Unit->SetSelectedVisual(false);
		}
	}
	Selected.Reset();
}

void UArmyCommandComponent::SelectUnits(const TArray<AHeroUnit*>& InUnits, bool bAdditive)
{
	if (!bAdditive)
	{
		ClearSelection();
	}
	const AHeroRTSPlayerState* Me = GetOwnerPlayerState();
	for (AHeroUnit* Unit : InUnits)
	{
		if (IsValid(Unit) && !Unit->IsDead() && Unit->GetOwningPlayer() == Me && Me)
		{
			Selected.AddUnique(Unit);
			Unit->SetSelectedVisual(true);
		}
	}
}

bool UArmyCommandComponent::HandleSelectClick(const FHitResult& Hit, bool bAdditive)
{
	PruneSelection();

	AHeroUnit* Unit = Cast<AHeroUnit>(Hit.GetActor());
	const bool bMine = Unit && !Unit->IsDead() && Unit->GetOwningPlayer() == GetOwnerPlayerState();
	if (!bMine)
	{
		if (!bAdditive)
		{
			ClearSelection();
		}
		return false;
	}

	if (bAdditive && Selected.Contains(Unit))
	{
		Selected.Remove(Unit);
		Unit->SetSelectedVisual(false);
		return true;
	}

	SelectUnits({ Unit }, bAdditive);
	return true;
}

bool UArmyCommandComponent::HandleOrderClick(const FHitResult& Hit)
{
	PruneSelection();
	TArray<AHeroUnit*> Units = GetSelectedUnits();
	if (Units.IsEmpty())
	{
		return false;
	}
	ServerIssueOrder(Units, Hit.ImpactPoint, Hit.GetActor());
	return true;
}

// ---------------------------------------------------------------------------------------------
// Orders (server)
// ---------------------------------------------------------------------------------------------

void UArmyCommandComponent::ServerIssueOrder_Implementation(const TArray<AHeroUnit*>& InUnits,
	FVector_NetQuantize Location, AActor* Target)
{
	// The server owns the rules: only players in command view give orders.
	const AHeroPlayerController* PC = Cast<AHeroPlayerController>(GetOwner());
	if (!PC || !PC->IsInCommandView())
	{
		return;
	}

	const int32 Taken = ExecuteOrder(GetOwnerPlayerState(), InUnits, Location, Target, FormationSpacing);
	UE_LOG(LogHeroRTS, Verbose, TEXT("%s ordered %d units at %s (target %s)"),
		*PC->GetName(), Taken, *Location.ToCompactString(), *GetNameSafe(Target));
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
