#include "Units/HeroUnitAIController.h"
#include "Art/HeroCharacterArtComponent.h"

#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/DamageType.h"
#include "Navigation/PathFollowingComponent.h"
#include "Units/HeroNavigation.h"
#include "Units/HeroUnit.h"
#include "Units/UnitTeams.h"

AHeroUnitAIController::AHeroUnitAIController()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AHeroUnitAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	HandledSerial = -1;
	// Spread the idle scans of a freshly trained squad over a few frames.
	AcquireTimer = FMath::FRandRange(0.f, AcquireInterval);
}

FGenericTeamId AHeroUnitAIController::GetGenericTeamId() const
{
	if (const AHeroUnit* Unit = GetPawn<AHeroUnit>())
	{
		return Unit->GetGenericTeamId();
	}
	return Super::GetGenericTeamId();
}

void AHeroUnitAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	AHeroUnit* Unit = GetPawn<AHeroUnit>();
	if (!Unit || Unit->IsDead())
	{
		return;
	}

	// Stunned (Shield Bash turns movement off): do nothing, then pick the order up again after.
	const UCharacterMovementComponent* Movement = Unit->GetCharacterMovement();
	if (Movement && Movement->MovementMode == MOVE_None)
	{
		if (!bStunned)
		{
			bStunned = true;
			bSteerDirectly = false;
			StopMovement();
		}
		return;
	}
	if (bStunned)
	{
		bStunned = false;
		HandledSerial = -1;
	}

	const bool bNewOrder = Unit->GetOrder().Serial != HandledSerial;
	if (bNewOrder)
	{
		HandledSerial = Unit->GetOrder().Serial;
		bSteerDirectly = false;
		RepathTimer = 0.f;
		StopMovement();
		ClearFocus(EAIFocusPriority::Gameplay);
	}

	switch (Unit->GetOrder().Type)
	{
	case EHeroUnitOrderType::Idle:
		TickIdle(Unit, DeltaSeconds);
		break;
	case EHeroUnitOrderType::Move:
		if (bNewOrder)
		{
			MoveTowards(Unit, Unit->GetOrder().Location, nullptr, MoveAcceptanceRadius);
		}
		TickMove(Unit);
		break;
	case EHeroUnitOrderType::Attack:
		RepathTimer -= DeltaSeconds;
		TickAttack(Unit);
		break;
	}

	if (bSteerDirectly)
	{
		const FVector ToGoal = (SteerGoal - Unit->GetActorLocation()).GetSafeNormal2D();
		Unit->AddMovementInput(ToGoal);
	}
}

void AHeroUnitAIController::TickIdle(AHeroUnit* Unit, float DeltaSeconds)
{
	AcquireTimer -= DeltaSeconds;
	if (AcquireTimer > 0.f)
	{
		return;
	}
	AcquireTimer = AcquireInterval;

	if (AActor* Enemy = FindNearestEnemy(Unit, Unit->GetAggroRange()))
	{
		Unit->OrderAttack(Enemy, /*bAutoAcquired*/ true);
	}
}

void AHeroUnitAIController::TickMove(AHeroUnit* Unit)
{
	const FVector Goal = Unit->GetOrder().Location;
	const bool bArrived = FVector::Dist2D(Unit->GetActorLocation(), Goal) <= MoveAcceptanceRadius;
	const bool bPathDone = !bSteerDirectly && GetMoveStatus() == EPathFollowingStatus::Idle;
	if (bArrived || bPathDone)
	{
		bSteerDirectly = false;
		Unit->OrderStop();
	}
}

void AHeroUnitAIController::TickAttack(AHeroUnit* Unit)
{
	const FHeroUnitOrder& Order = Unit->GetOrder();
	AActor* Target = Order.Target.Get();
	if (!AHeroUnit::IsAliveTarget(Target))
	{
		bSteerDirectly = false;
		Unit->OrderStop();
		return;
	}

	const float Distance = EdgeDistance(Unit, Target);
	if (Order.bAutoAcquired && Distance > Unit->GetAggroRange() * LeashFactor)
	{
		bSteerDirectly = false;
		Unit->OrderStop();
		return;
	}

	if (Distance > Unit->GetAttackRange())
	{
		if (RepathTimer <= 0.f)
		{
			RepathTimer = ChaseRepathInterval;
			MoveTowards(Unit, Target->GetActorLocation(), Target, Unit->GetAttackRange() * 0.8f);
		}
		return;
	}

	// In range: stop, face the target and swing when the cooldown allows.
	if (bSteerDirectly || GetMoveStatus() != EPathFollowingStatus::Idle)
	{
		bSteerDirectly = false;
		StopMovement();
		RepathTimer = 0.f;
	}

	const FVector ToTarget = (Target->GetActorLocation() - Unit->GetActorLocation()).GetSafeNormal2D();
	if (!ToTarget.IsNearlyZero())
	{
		Unit->SetActorRotation(ToTarget.Rotation());
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastAttackTime >= Unit->GetAttackCooldown())
	{
		LastAttackTime = Now;
		UGameplayStatics::ApplyDamage(Target, Unit->GetOutgoingDamage(), this, Unit, UDamageType::StaticClass());
		UHeroCharacterArtComponent* Art = Unit->FindComponentByClass<UHeroCharacterArtComponent>();
		if (Art && Art->IsArtApplied())
		{
			Art->PlayAction(EHeroArtAction::Attack);
		}
#if ENABLE_DRAW_DEBUG
		else
		{
			// Placeholder hit feedback when there is no attack animation.
			DrawDebugLine(GetWorld(), Unit->GetActorLocation(), Target->GetActorLocation(), FColor::Red, false, 0.15f, 0, 3.f);
		}
#endif
	}
}

void AHeroUnitAIController::MoveTowards(AHeroUnit* Unit, const FVector& Goal, AActor* GoalActor, float Acceptance)
{
	const bool bUsePathfinding = LevelHasNavMesh();
	EPathFollowingRequestResult::Type Result = EPathFollowingRequestResult::Failed;
	FVector Beside;
	if (GoalActor && !GoalActor->IsA<APawn>()
		&& HeroNavigation::FindApproachPoint(GetWorld(), Unit->GetActorLocation(), GoalActor, Unit->GetSimpleCollisionRadius() + 20.f, Beside))
	{
		// Something solid: path to its near side rather than to its middle.
		Result = MoveToLocation(Beside, 30.f, /*bStopOnOverlap*/ false, /*bUsePathfinding*/ true,
			/*bProjectDestinationToNavigation*/ true, /*bCanStrafe*/ true, /*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
	}
	else if (GoalActor)
	{
		Result = MoveToActor(GoalActor, Acceptance, /*bStopOnOverlap*/ true, bUsePathfinding,
			/*bCanStrafe*/ true, /*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
	}
	else
	{
		Result = MoveToLocation(Goal, Acceptance, /*bStopOnOverlap*/ true, bUsePathfinding,
			/*bProjectDestinationToNavigation*/ bUsePathfinding, /*bCanStrafe*/ true,
			/*FilterClass*/ nullptr, /*bAllowPartialPath*/ true);
	}

	// No nav system or no path at all: walk straight at it.
	bSteerDirectly = Result == EPathFollowingRequestResult::Failed;
	SteerGoal = Goal;
}

bool AHeroUnitAIController::LevelHasNavMesh() const
{
	return HeroNavigation::HasNavMesh(GetWorld());
}

float AHeroUnitAIController::EdgeDistance(const AHeroUnit* Unit, const AActor* Target)
{
	const float Centre = FVector::Dist2D(Unit->GetActorLocation(), Target->GetActorLocation());
	return FMath::Max(0.f, Centre - Unit->GetSimpleCollisionRadius() - Target->GetSimpleCollisionRadius());
}

AActor* AHeroUnitAIController::FindNearestEnemy(const AHeroUnit* Unit, float Radius)
{
	if (!Unit || !Unit->GetWorld())
	{
		return nullptr;
	}

	// GUESS: idle units only react to pawns (units, heroes, stand-ins). Buildings are attacked on order.
	AActor* Best = nullptr;
	float BestDistSq = FMath::Square(Radius);
	for (TActorIterator<APawn> It(Unit->GetWorld()); It; ++It)
	{
		APawn* Candidate = *It;
		if (Candidate == Unit || !AHeroUnit::IsAliveTarget(Candidate)
			|| !HeroRTSTeams::AreEnemies(Unit->GetTeamId(), HeroRTSTeams::GetTeamOf(Candidate)))
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(Unit->GetActorLocation(), Candidate->GetActorLocation());
		if (DistSq <= BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Candidate;
		}
	}
	return Best;
}
