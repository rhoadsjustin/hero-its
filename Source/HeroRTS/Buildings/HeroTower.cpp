#include "Buildings/HeroTower.h"

#include "Buildings/BuildingTeams.h"
#include "Feedback/HeroFeedbackSubsystem.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

AHeroTower::AHeroTower()
{
	// Code fallbacks; the tuned numbers live in Config/DefaultGame.ini.
	MaxHealth = 1200.f;
	Cost = FResourceAmount(100, 150);
	FootprintExtent = FVector(150.f, 150.f, 400.f);
}

void AHeroTower::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(FireTimer, this, &ThisClass::OnFireTimer, FireInterval, true, FireInterval);
	}
}

void AHeroTower::HandleDestroyedOnServer()
{
	GetWorldTimerManager().ClearTimer(FireTimer);
	Super::HandleDestroyedOnServer();
}

AActor* AHeroTower::FindTarget() const
{
	const FVector Origin = GetActorLocation();

	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(HeroTowerTarget), false, this);

	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Origin, FQuat::Identity, Objects,
		FCollisionShape::MakeSphere(Range), Params);

	AActor* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Candidate = Overlap.GetActor();
		if (!IsValid(Candidate) || Candidate == this)
		{
			continue;
		}

		// Only pawns (hero, units, dummies) and standing buildings are targets, not props.
		const AHeroBuilding* Building = Cast<AHeroBuilding>(Candidate);
		if (Building ? Building->IsDestroyed() : !Candidate->IsA<APawn>())
		{
			continue;
		}
		if (!Candidate->CanBeDamaged() || !HeroBuildingTeams::AreEnemies(this, Candidate))
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(Origin, Candidate->GetActorLocation());
		if (DistSq <= FMath::Square(Range) && DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Candidate;
		}
	}
	return Best;
}

AActor* AHeroTower::FireOnce()
{
	if (!HasAuthority() || IsDestroyed())
	{
		return nullptr;
	}
	AActor* Target = FindTarget();
	if (!Target)
	{
		return nullptr;
	}

	// No instigating controller on purpose: hero XP is for the hero's own kills, and the game mode
	// credits a kill to whichever controller is passed here. The tower itself carries the team, so
	// friendly-fire checks and "hit back at the attacker" still work from the damage causer.
	UGameplayStatics::ApplyDamage(Target, DamagePerShot, nullptr, this, UDamageType::StaticClass());

	MulticastShotFired(Target->GetActorLocation());
	return Target;
}

void AHeroTower::MulticastShotFired_Implementation(FVector_NetQuantize At)
{
	UHeroFeedbackSubsystem::TowerShot(this, GetActorLocation() + FVector(0.f, 0.f, FootprintExtent.Z), At);
}

void AHeroTower::OnFireTimer()
{
	FireOnce();
}
