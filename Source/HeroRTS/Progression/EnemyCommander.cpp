#include "Progression/EnemyCommander.h"

#include "Buildings/HeroBuilding.h"
#include "Buildings/HeroTownHall.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Hero/HeroCharacter.h"
#include "HeroRTS.h"
#include "Progression/HeroRTSProgressionSettings.h"
#include "Progression/ProgressionStandIns.h"
#include "TimerManager.h"
#include "Units/ArmySubsystem.h"
#include "Units/HeroNavigation.h"
#include "Units/HeroUnit.h"
#include "Units/HeroUnitAIController.h"

namespace
{
	// Wave units hit their goal once this close (cm, centre to centre, 2D).
	constexpr float GoalEngageDistance = 1400.f;
	// Each attack-move leg is this long before the unit looks around again.
	constexpr float LegLength = 900.f;
	// Defenders that wandered further than this from their post walk back.
	constexpr float DefenderLeash = 1200.f;
}

AEnemyCommander::AEnemyCommander()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
}

void AEnemyCommander::SetTownHall(AProgressionStandIn* InTownHall)
{
	TownHall = InTownHall;
	if (TownHall)
	{
		// AInfo has no root component, so the actor's own location is always the origin.
		Home = TownHall->GetActorLocation();
	}
}

void AEnemyCommander::BeginPlay()
{
	Super::BeginPlay();
	if (!HasAuthority())
	{
		return;
	}
	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	const float Now = GetWorld()->GetTimeSeconds();
	NextWaveTime = Settings->EnemyFirstWaveSeconds > 0.f ? Now + Settings->EnemyFirstWaveSeconds : -1.f;
	GetWorldTimerManager().SetTimer(ThinkTimer, this, &ThisClass::OnThink, ThinkInterval, true, 0.1f);
}

uint8 AEnemyCommander::GetTeamId() const
{
	return TownHall ? TownHall->GetTeamId() : 1;
}

bool AEnemyCommander::IsTownHallStanding() const
{
	return IsValid(TownHall) && !TownHall->IsDead();
}

FVector AEnemyCommander::GetFront() const
{
	// Toward the nearest enemy building or hero, or the world origin when there is none yet.
	const FVector From = Home;
	FVector Toward = -From;
	if (const AActor* Goal = FindWaveGoal())
	{
		Toward = Goal->GetActorLocation() - From;
	}
	Toward.Z = 0.f;
	return Toward.IsNearlyZero() ? FVector::BackwardVector : Toward.GetSafeNormal();
}

FVector AEnemyCommander::GetDefenderPost(int32 Slot) const
{
	// A half ring in front of the town hall, facing the player.
	const int32 Count = FMath::Max(1, Defenders.Num());
	const float Spread = 140.f;
	const float Angle = FMath::DegreesToRadians(-Spread * 0.5f + Spread * (Count == 1 ? 0.5f : float(Slot) / (Count - 1)));
	const FVector Front = GetFront().RotateAngleAxis(FMath::RadiansToDegrees(Angle), FVector::UpVector);
	return Home + Front * 650.f;
}

int32 AEnemyCommander::GetLivingDefenders() const
{
	int32 Alive = 0;
	for (const AHeroUnit* Unit : Defenders)
	{
		Alive += (IsValid(Unit) && !Unit->IsDead()) ? 1 : 0;
	}
	return Alive;
}

int32 AEnemyCommander::GetLivingAttackers() const
{
	int32 Alive = 0;
	for (const AHeroUnit* Unit : Attackers)
	{
		Alive += (IsValid(Unit) && !Unit->IsDead()) ? 1 : 0;
	}
	return Alive;
}

void AEnemyCommander::SpawnDefender(int32 Slot)
{
	UArmySubsystem* Army = GetWorld()->GetSubsystem<UArmySubsystem>();
	if (!Army || !Defenders.IsValidIndex(Slot))
	{
		return;
	}
	const FVector Post = GetDefenderPost(Slot) + FVector(0.f, 0.f, 100.f);
	AHeroUnit* Unit = Army->SpawnUnitForTeam(GetTeamId(), AHeroUnit::StaticClass(), FTransform(GetFront().Rotation(), Post));
	Defenders[Slot] = Unit;
}

int32 AEnemyCommander::PickWaveTeam(int32 Wave) const
{
	// Always going for the nearest town hall would send every wave at whichever player happened to
	// build a step closer.
	TArray<int32> Teams;
	for (TActorIterator<AHeroTownHall> It(GetWorld()); It; ++It)
	{
		if (IsValid(*It) && !It->IsDestroyed() && It->GetTeamId() != GetTeamId())
		{
			Teams.AddUnique(It->GetTeamId());
		}
	}
	Teams.Sort();
	return Teams.Num() > 0 ? Teams[FMath::Max(0, Wave) % Teams.Num()] : INDEX_NONE;
}

AActor* AEnemyCommander::FindWaveGoal(int32 OnlyTeam) const
{
	const uint8 Team = GetTeamId();
	const FVector From = Home;

	// 1. The nearest enemy town hall. 2. Any other enemy building. 3. An enemy hero.
	AActor* BestTownHall = nullptr;
	AActor* BestBuilding = nullptr;
	float TownHallDist = MAX_flt;
	float BuildingDist = MAX_flt;
	for (TActorIterator<AHeroBuilding> It(GetWorld()); It; ++It)
	{
		AHeroBuilding* Building = *It;
		if (!IsValid(Building) || Building->IsDestroyed() || Building->GetTeamId() == Team
			|| (OnlyTeam != INDEX_NONE && Building->GetTeamId() != OnlyTeam))
		{
			continue;
		}
		const float D = FVector::DistSquared2D(From, Building->GetActorLocation());
		if (Building->IsA<AHeroTownHall>() && D < TownHallDist)
		{
			TownHallDist = D;
			BestTownHall = Building;
		}
		if (D < BuildingDist)
		{
			BuildingDist = D;
			BestBuilding = Building;
		}
	}
	if (BestTownHall)
	{
		return BestTownHall;
	}
	if (BestBuilding)
	{
		return BestBuilding;
	}

	AActor* BestHero = nullptr;
	float HeroDist = MAX_flt;
	for (TActorIterator<AHeroCharacter> It(GetWorld()); It; ++It)
	{
		AHeroCharacter* Hero = *It;
		if (!IsValid(Hero) || Hero->IsDead() || Hero->GetGenericTeamId().GetId() == Team
			|| (OnlyTeam != INDEX_NONE && Hero->GetGenericTeamId().GetId() != OnlyTeam))
		{
			continue;
		}
		const float D = FVector::DistSquared2D(From, Hero->GetActorLocation());
		if (D < HeroDist)
		{
			HeroDist = D;
			BestHero = Hero;
		}
	}
	// Nothing left of that team: anyone will do.
	return !BestHero && OnlyTeam != INDEX_NONE ? FindWaveGoal() : BestHero;
}

int32 AEnemyCommander::LaunchWave()
{
	UArmySubsystem* Army = GetWorld()->GetSubsystem<UArmySubsystem>();
	if (!HasAuthority() || !Army || !IsTownHallStanding())
	{
		return 0;
	}
	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	const int32 Size = FMath::Clamp(Settings->EnemyFirstWaveSize + WavesLaunched, 1, FMath::Max(1, Settings->EnemyMaxWaveSize));
	const int32 TargetTeam = PickWaveTeam(WavesLaunched);
	const AActor* Goal = FindWaveGoal(TargetTeam);
	const FVector Front = Goal ? (Goal->GetActorLocation() - Home).GetSafeNormal2D() : GetFront();
	const FVector Side = FVector::CrossProduct(Front, FVector::UpVector);
	const FVector Gate = Home + Front * 900.f + FVector(0.f, 0.f, 100.f);

	int32 Spawned = 0;
	for (int32 i = 0; i < Size; ++i)
	{
		const FVector At = Gate + Side * ((i - (Size - 1) * 0.5f) * 150.f);
		if (AHeroUnit* Unit = Army->SpawnUnitForTeam(GetTeamId(), AHeroUnit::StaticClass(), FTransform(Front.Rotation(), At)))
		{
			Attackers.Add(Unit);
			AttackerTeams.Add(Unit, TargetTeam);
			++Spawned;
		}
	}
	++WavesLaunched;
	UE_LOG(LogHeroRTS, Log, TEXT("Enemy wave %d: %d units heading for %s"), WavesLaunched, Spawned, *GetNameSafe(Goal));
	UpdateUnits();
	return Spawned;
}

void AEnemyCommander::CommandAttacker(AHeroUnit* Unit, AActor* Goal)
{
	const FHeroUnitOrder& Order = Unit->GetOrder();
	const AActor* Current = Order.Target.Get();
	const bool bFightingPawn = Order.Type == EHeroUnitOrderType::Attack && Current && Current->IsA<APawn>() && AHeroUnit::IsAliveTarget(Current);
	if (bFightingPawn)
	{
		return;
	}

	// Attack-move: anything hostile nearby comes first, even when already hitting a building.
	if (AActor* Enemy = AHeroUnitAIController::FindNearestEnemy(Unit, Unit->GetAggroRange()))
	{
		Unit->OrderAttack(Enemy, /*bAutoAcquired*/ true);
		return;
	}
	if (!Goal)
	{
		if (Order.Type != EHeroUnitOrderType::Idle)
		{
			Unit->OrderStop();
		}
		return;
	}
	if (Order.Type == EHeroUnitOrderType::Attack && Current == Goal)
	{
		return;
	}
	const FVector ToGoal = Goal->GetActorLocation() - Unit->GetActorLocation();
	if (ToGoal.Size2D() <= GoalEngageDistance)
	{
		Unit->OrderAttack(Goal);
		return;
	}
	// Walk the next leg unless already walking one that is still ahead.
	if (Order.Type != EHeroUnitOrderType::Move
		|| FVector::Dist2D(Unit->GetActorLocation(), Order.Location) < 150.f)
	{
		// Round buildings, rocks and trees: the goal itself is solid, so path to its near side.
		FVector Beside;
		const FVector End = HeroNavigation::FindApproachPoint(GetWorld(), Unit->GetActorLocation(), Goal, 60.f, Beside)
			? Beside : Goal->GetActorLocation();
		const FVector Leg = HeroNavigation::PointAlongPath(GetWorld(), Unit->GetActorLocation(), End, LegLength);
		Unit->OrderMove(Leg);
	}
}

void AEnemyCommander::UpdateUnits()
{
	// Attackers: attack-move toward the goal.
	TMap<int32, AActor*> Goals;
	for (int32 i = Attackers.Num() - 1; i >= 0; --i)
	{
		AHeroUnit* Unit = Attackers[i];
		if (!IsValid(Unit) || Unit->IsDead())
		{
			AttackerTeams.Remove(Unit);
			Attackers.RemoveAtSwap(i);
			continue;
		}
		const int32* Sent = AttackerTeams.Find(Unit);
		const int32 TargetTeam = Sent ? *Sent : INDEX_NONE;
		AActor** Known = Goals.Find(TargetTeam);
		CommandAttacker(Unit, Known ? *Known : Goals.Add(TargetTeam, FindWaveGoal(TargetTeam)));
	}

	// Defenders: fight near their post (their own AI picks targets when idle), walk back if drawn off.
	for (int32 Slot = 0; Slot < Defenders.Num(); ++Slot)
	{
		AHeroUnit* Unit = Defenders[Slot];
		if (!IsValid(Unit) || Unit->IsDead())
		{
			continue;
		}
		const FVector Post = GetDefenderPost(Slot);
		const bool bFar = FVector::Dist2D(Unit->GetActorLocation(), Post) > DefenderLeash;
		if (bFar && Unit->GetOrder().Type != EHeroUnitOrderType::Move)
		{
			Unit->OrderMove(Post);
		}
	}
}

void AEnemyCommander::OnThink()
{
	if (!IsTownHallStanding())
	{
		// The base is gone: survivors keep fighting on their own, but nothing new comes.
		UpdateUnits();
		return;
	}

	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	const float Now = GetWorld()->GetTimeSeconds();

	if (!bDefendersPlaced)
	{
		bDefendersPlaced = true;
		Defenders.SetNum(Settings->EnemyDefenderCount);
		for (int32 Slot = 0; Slot < Defenders.Num(); ++Slot)
		{
			SpawnDefender(Slot);
		}
		NextDefenderTime = Now + Settings->EnemyDefenderReplaceSeconds;
	}
	else if (Now >= NextDefenderTime)
	{
		// Replace one fallen defender at a time.
		NextDefenderTime = Now + Settings->EnemyDefenderReplaceSeconds;
		for (int32 Slot = 0; Slot < Defenders.Num(); ++Slot)
		{
			if (!IsValid(Defenders[Slot]) || Defenders[Slot]->IsDead())
			{
				SpawnDefender(Slot);
				break;
			}
		}
	}

	if (NextWaveTime >= 0.f && Now >= NextWaveTime)
	{
		NextWaveTime = Now + Settings->EnemyWaveIntervalSeconds;
		LaunchWave();
	}

	UpdateUnits();
}
