#include "Units/ArmySubsystem.h"

#include "Buildings/HeroBarracks.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/HeroRTSPlayerState.h"
#include "HeroRTS.h"
#include "Units/HeroUnit.h"

int32 UArmySubsystem::ComputeArmyCap(int32 HeroLevel, int32 Base, int32 PerLevel, int32 Max)
{
	const int32 Level = FMath::Max(1, HeroLevel);
	return FMath::Clamp(Base + (Level - 1) * PerLevel, 0, Max);
}

void UArmySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// The barracks asks before queueing a unit. The hook is static (shared by every world), so it
	// looks up the army subsystem of whichever world the barracks is in.
	AHeroBarracks::CanTrainUnit.BindLambda([](const AHeroBarracks* Barracks, const AHeroRTSPlayerState* Player)
	{
		const UWorld* World = Barracks ? Barracks->GetWorld() : nullptr;
		const UArmySubsystem* Army = World ? World->GetSubsystem<UArmySubsystem>() : nullptr;
		// Units still in the queue count too, so a full queue can't overshoot the cap.
		return !Army || !Player
			|| Army->GetArmySize(Player) + Army->CountQueuedUnits(Player) < Army->GetArmyCap(Player);
	});
}

int32 UArmySubsystem::CountQueuedUnits(const AHeroRTSPlayerState* Player) const
{
	int32 Queued = 0;
	for (TActorIterator<AHeroBarracks> It(GetWorld()); It; ++It)
	{
		if (It->GetOwningPlayer() == Player)
		{
			Queued += It->GetQueueLength();
		}
	}
	return Queued;
}

bool UArmySubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

int32 UArmySubsystem::GetArmyCap(const AHeroRTSPlayerState* Player) const
{
	return Player ? ComputeArmyCap(Player->GetHeroLevel(), BaseArmyCap, ArmyCapPerHeroLevel, MaxArmyCap) : 0;
}

int32 UArmySubsystem::GetArmySize(const AHeroRTSPlayerState* Player) const
{
	return GetUnitsOf(Player).Num();
}

bool UArmySubsystem::CanAddUnit(const AHeroRTSPlayerState* Player) const
{
	return Player && GetArmySize(Player) < GetArmyCap(Player);
}

TArray<AHeroUnit*> UArmySubsystem::GetUnitsOf(const AHeroRTSPlayerState* Player) const
{
	TArray<AHeroUnit*> Result;
	if (!Player)
	{
		return Result;
	}
	for (AHeroUnit* Unit : Units)
	{
		if (IsValid(Unit) && !Unit->IsDead() && Unit->GetOwningPlayer() == Player)
		{
			Result.Add(Unit);
		}
	}
	return Result;
}

AHeroUnit* UArmySubsystem::SpawnUnitFor(AHeroRTSPlayerState* Player, TSubclassOf<AHeroUnit> UnitClass, const FTransform& Transform)
{
	UWorld* World = GetWorld();
	if (!Player || !World || World->GetNetMode() == NM_Client)
	{
		return nullptr;
	}
	if (!CanAddUnit(Player))
	{
		UE_LOG(LogHeroRTS, Log, TEXT("%s is at the army cap (%d)"), *Player->GetPlayerName(), GetArmyCap(Player));
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	Params.bDeferConstruction = true;
	UClass* Class = UnitClass ? UnitClass.Get() : AHeroUnit::StaticClass();
	AHeroUnit* Unit = World->SpawnActor<AHeroUnit>(Class, Transform, Params);
	if (!Unit)
	{
		return nullptr;
	}
	Unit->SetOwningPlayer(Player);
	Unit->FinishSpawning(Transform);
	RegisterUnit(Unit);
	Player->RecordUnitTrained();
	return Unit;
}

AHeroUnit* UArmySubsystem::SpawnUnitForTeam(uint8 TeamId, TSubclassOf<AHeroUnit> UnitClass, const FTransform& Transform)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	Params.bDeferConstruction = true;
	UClass* Class = UnitClass ? UnitClass.Get() : AHeroUnit::StaticClass();
	AHeroUnit* Unit = World->SpawnActor<AHeroUnit>(Class, Transform, Params);
	if (!Unit)
	{
		return nullptr;
	}
	Unit->SetTeamId(TeamId);
	Unit->FinishSpawning(Transform);
	RegisterUnit(Unit);
	return Unit;
}

void UArmySubsystem::RegisterUnit(AHeroUnit* Unit)
{
	if (!IsValid(Unit) || Unit->IsDead() || Units.Contains(Unit))
	{
		return;
	}
	Units.Add(Unit);
	if (AHeroRTSPlayerState* Player = Unit->GetOwningPlayer())
	{
		WatchHeroLevel(Player);
		OnArmyChanged.Broadcast(Player);
	}
}

void UArmySubsystem::UnregisterUnit(AHeroUnit* Unit)
{
	if (Units.Remove(Unit) > 0 && Unit)
	{
		if (AHeroRTSPlayerState* Player = Unit->GetOwningPlayer())
		{
			OnArmyChanged.Broadcast(Player);
		}
	}
}

void UArmySubsystem::WatchHeroLevel(AHeroRTSPlayerState* Player)
{
	if (!Player || WatchedPlayers.Contains(Player))
	{
		return;
	}
	WatchedPlayers.Add(Player);
	Player->OnHeroLevelChanged.AddUObject(this, &UArmySubsystem::HandleHeroLevelChanged);
}

void UArmySubsystem::HandleHeroLevelChanged(AHeroRTSPlayerState* Player)
{
	// The cap is computed on demand; this just tells listeners (HUD, barracks) it moved.
	OnArmyChanged.Broadcast(Player);
}
