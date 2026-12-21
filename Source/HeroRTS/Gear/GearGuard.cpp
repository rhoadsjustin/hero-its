#include "Gear/GearGuard.h"

#include "TimerManager.h"
#include "Units/HeroUnitAIController.h"

namespace
{
	// Close enough to the post to count as standing on it (cm).
	constexpr float PostRadius = 120.f;
}

AGearGuard::AGearGuard()
{
	// GUESS: tougher than a trained soldier: three of them cost an Age 1 hero about a third of its
	// health. Slower to notice, so passers-by who keep their distance are left alone.
	MaxHealth = 220.f;
	AttackDamage = 18.f;
	AggroRange = 750.f;
}

AGearGuardChampion::AGearGuardChampion()
{
	MaxHealth = 700.f;
	AttackDamage = 40.f;
	AttackCooldown = 1.5f;
}

void AGearGuard::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(PostTimer, this, &ThisClass::CheckPost, 0.5f, true, FMath::FRandRange(0.1f, 0.5f));
	}
}

void AGearGuard::SetPost(const FVector& Location, const FRotator& Facing)
{
	Post = Location;
	PostFacing = Facing;
	bHasPost = true;
}

void AGearGuard::CheckPost()
{
	if (!HasAuthority() || !bHasPost || IsDead())
	{
		return;
	}
	const float Distance = FVector::Dist2D(GetActorLocation(), Post);
	const EHeroUnitOrderType Doing = GetOrder().Type;

	if (Doing == EHeroUnitOrderType::Move)
	{
		return; // already on the way back
	}
	if (Distance <= PostRadius)
	{
		if (bReturning)
		{
			bReturning = false;
			Health = MaxHealth;
			SetActorRotation(PostFacing);
		}
		return;
	}
	const bool bTooFar = Distance > LeashDistance;
	const bool bNothingToFight = Doing == EHeroUnitOrderType::Idle && !AHeroUnitAIController::FindNearestEnemy(this, AggroRange);
	if (bTooFar || bNothingToFight)
	{
		bReturning = true;
		OrderMove(Post);
	}
}
