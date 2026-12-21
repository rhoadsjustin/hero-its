#include "Progression/ProgressionStandIns.h"

#include "Abilities/WarlordCombatLibrary.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "Hero/HeroCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Units/HeroUnit.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/HeroRTSGameMode.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/Controller.h"
#include "Net/UnrealNetwork.h"
#include "Progression/HeroRTSProgressionSettings.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"


AProgressionStandIn::AProgressionStandIn()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Body->SetCanEverAffectNavigation(true);
	Body->bFillCollisionUnderneathForNavmesh = true; // otherwise the hollow inside counts as floor
	RootComponent = Body;
}

void AProgressionStandIn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AProgressionStandIn, Health);
	DOREPLIFETIME(AProgressionStandIn, bDead);
}

void AProgressionStandIn::BeginPlay()
{
	Super::BeginPlay();
	HomeTransform = GetActorTransform();
	if (HasAuthority())
	{
		if (MaxHealth <= 0.f)
		{
			MaxHealth = GetDefaultMaxHealth();
		}
		Health = MaxHealth;
	}
}

float AProgressionStandIn::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || bDead || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	// No friendly fire on stand-ins.
	if (EventInstigator)
	{
		if (const AHeroRTSPlayerState* PS = EventInstigator->GetPlayerState<AHeroRTSPlayerState>())
		{
			if (PS->GetTeamId() == TeamId)
			{
				return 0.f;
			}
		}
	}

	if (IsStructure())
	{
		// Same rule as real buildings: heroes are poor at knocking down walls.
		DamageAmount *= UWarlordCombatLibrary::GetBuildingDamageMultiplier(DamageCauser);
	}
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	Health = FMath::Max(0.f, Health - Applied);
	if (Health <= 0.f)
	{
		bDead = true;
		SetDeadVisuals(true);
		if (AHeroRTSGameMode* GM = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
		{
			GM->ReportKill(this, EventInstigator);
		}
		OnDied(EventInstigator);
	}
	return Applied;
}

void AProgressionStandIn::Revive()
{
	if (!HasAuthority())
	{
		return;
	}
	SetActorTransform(HomeTransform, false, nullptr, ETeleportType::ResetPhysics);
	Health = MaxHealth;
	bDead = false;
	SetDeadVisuals(false);
}

void AProgressionStandIn::SetDeadVisuals(bool bIsDead)
{
	// Hidden and collision replicate, so clients see the same. Chaos visuals belong to Buildings/.
	SetActorHiddenInGame(bIsDead);
	SetActorEnableCollision(!bIsDead);
}

// --- Town hall ---

AEnemyTownHallStandIn::AEnemyTownHallStandIn()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Body->SetStaticMesh(Cube.Object);
	}
	Body->SetRelativeScale3D(FVector(6.f, 6.f, 4.f)); // 6 m x 6 m x 4 m block
}

void AEnemyTownHallStandIn::BeginPlay()
{
	Super::BeginPlay();
	if (AHeroRTSGameMode* GM = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
	{
		GM->RegisterTownHall(this, TeamId);
	}
}

float AEnemyTownHallStandIn::GetDefaultMaxHealth() const
{
	return GetDefault<UHeroRTSProgressionSettings>()->EnemyTownHallHealth;
}

// --- Enemy hero ---

AEnemyHeroStandIn::AEnemyHeroStandIn()
{
	PrimaryActorTick.bCanEverTick = true;
	Body->SetMobility(EComponentMobility::Movable);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		Body->SetStaticMesh(Cylinder.Object);
	}
	Body->SetRelativeScale3D(FVector(1.f, 1.f, 2.f)); // hero sized, a little bulkier than the player's
}

AActor* AEnemyHeroStandIn::FindCombatTarget() const
{
	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	const FVector Home = HomeTransform.GetLocation();
	AActor* Best = nullptr;
	float BestDistSq = FMath::Square(Settings->EnemyHeroAggroRange);
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		APawn* Pawn = *It;
		if (!IsValid(Pawn) || !Pawn->CanBeDamaged())
		{
			continue;
		}
		uint8 PawnTeam = 255;
		if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(Pawn))
		{
			if (Hero->IsDead())
			{
				continue;
			}
			PawnTeam = Hero->GetGenericTeamId().GetId();
		}
		else if (const AHeroUnit* Unit = Cast<AHeroUnit>(Pawn))
		{
			if (Unit->IsDead())
			{
				continue;
			}
			PawnTeam = Unit->GetTeamId();
		}
		else
		{
			continue;
		}
		if (PawnTeam == 255 || PawnTeam == TeamId)
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(Home, Pawn->GetActorLocation());
		if (DistSq <= BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Pawn;
		}
	}
	return Best;
}

void AEnemyHeroStandIn::StepToward(const FVector& Goal, float DeltaSeconds)
{
	FVector To = Goal - GetActorLocation();
	To.Z = 0.f;
	const float Step = GetDefault<UHeroRTSProgressionSettings>()->EnemyHeroMoveSpeed * DeltaSeconds;
	if (To.Size() <= 1.f || Step <= 0.f)
	{
		return;
	}
	const FVector Move = To.GetClampedToMaxSize(Step);
	SetActorRotation(To.Rotation());
	// Swept, so it stops against walls, buildings and whoever it is fighting.
	AddActorWorldOffset(Move, /*bSweep*/ true);
}

void AEnemyHeroStandIn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority() || bDead || UWarlordCombatLibrary::IsStunned(this))
	{
		return;
	}
	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	const FVector Home = HomeTransform.GetLocation();

	RetargetTimer -= DeltaSeconds;
	AActor* Target = CombatTarget.Get();
	const bool bTargetGone = !Target || !AHeroUnit::IsAliveTarget(Target)
		|| (Target->IsA<AHeroCharacter>() && CastChecked<AHeroCharacter>(Target)->IsDead())
		|| FVector::Dist2D(Home, Target->GetActorLocation()) > Settings->EnemyHeroLeashRange;
	if (bTargetGone || RetargetTimer <= 0.f)
	{
		RetargetTimer = 0.5f;
		Target = FindCombatTarget();
		CombatTarget = Target;
	}

	if (!Target)
	{
		// Nothing to fight: walk home.
		if (FVector::Dist2D(GetActorLocation(), Home) > 50.f)
		{
			StepToward(Home, DeltaSeconds);
		}
		return;
	}

	const float Edge = FMath::Max(0.f, FVector::Dist2D(GetActorLocation(), Target->GetActorLocation())
		- GetSimpleCollisionRadius() - Target->GetSimpleCollisionRadius());
	if (Edge > Settings->EnemyHeroAttackRange)
	{
		StepToward(Target->GetActorLocation(), DeltaSeconds);
		return;
	}

	const FVector Face = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (!Face.IsNearlyZero())
	{
		SetActorRotation(Face.Rotation());
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastAttackTime >= Settings->EnemyHeroAttackInterval)
	{
		LastAttackTime = Now;
		// No controller: kills by the enemy hero give nobody XP.
		UGameplayStatics::ApplyDamage(Target, Settings->EnemyHeroDamage, nullptr, this, UDamageType::StaticClass());
	}
}

void AEnemyHeroStandIn::BeginPlay()
{
	Super::BeginPlay();
	if (AHeroRTSGameMode* GM = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
	{
		GM->RegisterHero(this, TeamId, nullptr);
	}
}

void AEnemyHeroStandIn::Revive()
{
	Super::Revive();
	if (AHeroRTSGameMode* GM = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
	{
		GM->RegisterHero(this, TeamId, nullptr);
	}
}

float AEnemyHeroStandIn::GetDefaultMaxHealth() const
{
	return GetDefault<UHeroRTSProgressionSettings>()->EnemyHeroHealth;
}

// --- Target dummy ---

ATargetDummy::ATargetDummy()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		Body->SetStaticMesh(Cylinder.Object);
	}
	Body->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.8f));
}

float ATargetDummy::GetDefaultMaxHealth() const
{
	return GetDefault<UHeroRTSProgressionSettings>()->TargetDummyHealth;
}

void ATargetDummy::OnDied(AController* Killer)
{
	const float Delay = GetDefault<UHeroRTSProgressionSettings>()->TargetDummyRespawnDelay;
	GetWorldTimerManager().SetTimer(ReviveTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { Revive(); }), FMath::Max(Delay, 0.1f), false);
}
