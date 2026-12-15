#include "Progression/ProgressionStandIns.h"

#include "Components/StaticMeshComponent.h"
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
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		Body->SetStaticMesh(Cylinder.Object);
	}
	Body->SetRelativeScale3D(FVector(1.f, 1.f, 2.f)); // hero sized, a little bulkier than the player's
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
