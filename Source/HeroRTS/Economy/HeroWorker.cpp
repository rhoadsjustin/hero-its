#include "Economy/HeroWorker.h"

#include "AIController.h"
#include "Art/HeroCharacterArtComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Economy/ResourceDropOffComponent.h"
#include "Economy/ResourceNode.h"
#include "Buildings/HeroBuilding.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/HeroRTSPlayerState.h"
#include "Gear/HeroGear.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "HeroRTS.h"
#include "Navigation/PathFollowingComponent.h"
#include "Net/UnrealNetwork.h"
#include "Units/HeroNavigation.h"
#include "UObject/ConstructorHelpers.h"

AHeroWorker::AHeroWorker()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	GetCapsuleComponent()->InitCapsuleSize(30.f, 70.f);
	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 540.f, 0.f);
	Move->MaxWalkSpeed = 350.f;

	// Smaller, squatter placeholder than the hero's cylinder so workers read differently.
	PlaceholderBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderBody"));
	PlaceholderBody->SetupAttachment(RootComponent);
	PlaceholderBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlaceholderBody->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.4f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMesh.Succeeded())
	{
		PlaceholderBody->SetStaticMesh(CylinderMesh.Object);
	}

	SelectionRing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SelectionRing"));
	SelectionRing->SetupAttachment(GetCapsuleComponent());
	SelectionRing->SetRelativeLocation(FVector(0.f, 0.f, -68.f));
	SelectionRing->SetRelativeScale3D(FVector(0.9f, 0.9f, 0.02f));
	SelectionRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SelectionRing->SetCanEverAffectNavigation(false);
	SelectionRing->SetCastShadow(false);
	SelectionRing->SetHiddenInGame(true);
	if (CylinderMesh.Succeeded())
	{
		SelectionRing->SetStaticMesh(CylinderMesh.Object);
	}

	// Skinned worker model from Content/Art; the placeholder cylinder stays if it is missing.
	ArtComponent = CreateDefaultSubobject<UHeroCharacterArtComponent>(TEXT("Art"));
	ArtComponent->Art = FHeroCharacterArtSet::ForCharacter(TEXT("Worker"));
	ArtComponent->AddPlaceholder(PlaceholderBody);
}

void AHeroWorker::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AHeroWorker, TeamId);
	DOREPLIFETIME(AHeroWorker, WorkerState);
	DOREPLIFETIME(AHeroWorker, Carried);
}

void AHeroWorker::BeginPlay()
{
	Super::BeginPlay();
	WorkingResource = PreferredResource;
}

void AHeroWorker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HasAuthority())
	{
		StepGather(DeltaSeconds);
	}
	// Chops while gathering and standing still; walking takes over while it moves.
	ArtComponent->SetWorking(WorkerState == EWorkerState::Gathering);
}

void AHeroWorker::SetOwningPlayer(AHeroRTSPlayerState* InPlayer)
{
	if (!HasAuthority())
	{
		return;
	}
	OwningPlayer = InPlayer;
	if (InPlayer)
	{
		TeamId = InPlayer->GetTeamId();
	}
}

AHeroRTSPlayerState* AHeroWorker::GetOwningPlayer() const
{
	if (OwningPlayer.IsValid())
	{
		return OwningPlayer.Get();
	}

	// Workers placed in the level have no owner: credit the first player on their team.
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (GameState)
	{
		for (APlayerState* PS : GameState->PlayerArray)
		{
			AHeroRTSPlayerState* HeroPS = Cast<AHeroRTSPlayerState>(PS);
			if (HeroPS && HeroPS->GetTeamId() == TeamId)
			{
				return HeroPS;
			}
		}
	}
	return nullptr;
}

void AHeroWorker::OrderGather(AResourceNode* Node)
{
	if (!HasAuthority() || !IsValid(Node) || Node->IsDepleted())
	{
		return;
	}
	bAutoGather = true;
	TargetNode = Node;
	WorkingResource = Node->GetResourceType();
	PreferredResource = WorkingResource;
	GatherTimer = 0.f;

	// A worker carrying another resource takes it home first.
	const bool bCarryingOther = Carried.Get(WorkingResource == EHeroResource::Wood ? EHeroResource::Stone : EHeroResource::Wood) > 0;
	SetWorkerState(bCarryingOther ? EWorkerState::Returning : EWorkerState::MovingToNode);
}

void AHeroWorker::OrderStop()
{
	if (!HasAuthority())
	{
		return;
	}
	bAutoGather = false;
	TargetNode.Reset();
	StopMoving();
	SetWorkerState(EWorkerState::Idle);
}

void AHeroWorker::OrderMoveTo(const FVector& Location)
{
	if (!HasAuthority())
	{
		return;
	}
	bAutoGather = false;
	TargetNode.Reset();
	StopMoving();
	PointGoal = Location;
	bPointMoveIssued = false;
	SetWorkerState(EWorkerState::MovingToPoint);
}

bool AHeroWorker::OrderRepair(AHeroBuilding* Building)
{
	if (!HasAuthority() || !IsValid(Building) || !Building->NeedsRepair() || Building->GetTeamId() != TeamId)
	{
		return false;
	}
	StopMoving();
	TargetNode.Reset();
	RepairTarget = Building;
	// Back to gathering once the building is whole.
	bAutoGather = true;
	SetWorkerState(EWorkerState::Repairing);
	return true;
}

FResourceAmount AHeroWorker::ComputeRepairCost(const FResourceAmount& BuildCost, float MaxHealth, float HealthAdded,
	float CostShare, FVector2D& InOutCarry)
{
	if (MaxHealth <= 0.f || HealthAdded <= 0.f || CostShare <= 0.f)
	{
		return FResourceAmount();
	}
	const float Share = CostShare * HealthAdded / MaxHealth;
	InOutCarry.X += BuildCost.Wood * Share;
	InOutCarry.Y += BuildCost.Stone * Share;
	const FResourceAmount Due(FMath::FloorToInt(InOutCarry.X), FMath::FloorToInt(InOutCarry.Y));
	InOutCarry.X -= Due.Wood;
	InOutCarry.Y -= Due.Stone;
	return Due;
}

void AHeroWorker::SetSelectedVisual(bool bSelected)
{
	SelectionRing->SetHiddenInGame(!bSelected);
}

void AHeroWorker::StepGather(float DeltaSeconds)
{
	switch (WorkerState)
	{
	case EWorkerState::MovingToPoint:
		if (FVector::Dist2D(GetActorLocation(), PointGoal) <= PointArriveRange)
		{
			StopMoving();
			SetWorkerState(EWorkerState::Idle);
		}
		else
		{
			MoveTowardsPoint(PointGoal);
		}
		break;

	case EWorkerState::Repairing:
	{
		AHeroBuilding* Building = RepairTarget.Get();
		if (!Building || !Building->NeedsRepair())
		{
			RepairTarget.Reset();
			StopMoving();
			SetWorkerState(EWorkerState::Idle);
			break;
		}
		if (!IsInRange(Building))
		{
			MoveTowards(Building);
			break;
		}
		StopMoving();
		const float Wanted = FMath::Min(RepairPerSecond * DeltaSeconds, Building->GetMaxHealth() - Building->GetHealth());
		FVector2D Carry = RepairCostCarry;
		const FResourceAmount Due = ComputeRepairCost(Building->GetCost(), Building->GetMaxHealth(), Wanted, RepairCostShare, Carry);
		AHeroRTSPlayerState* Player = GetOwningPlayer();
		if (Due.Wood > 0 || Due.Stone > 0)
		{
			if (!Player || !Player->TrySpend(Due))
			{
				// Out of resources: stop and wait to be told again.
				UE_LOG(LogHeroRTS, Verbose, TEXT("%s stops repairing %s: can't pay"), *GetName(), *Building->GetName());
				RepairTarget.Reset();
				bAutoGather = false;
				SetWorkerState(EWorkerState::Idle);
				break;
			}
		}
		RepairCostCarry = Carry;
		Building->Repair(Wanted);
		break;
	}

	case EWorkerState::Idle:
		// A worker parked by the player keeps its load until it is told to work again.
		if (bAutoGather && (Carried.Wood > 0 || Carried.Stone > 0))
		{
			SetWorkerState(EWorkerState::Returning);
		}
		else if (bAutoGather && PickNode())
		{
			SetWorkerState(EWorkerState::MovingToNode);
		}
		break;

	case EWorkerState::MovingToNode:
		if (!TargetNode.IsValid() && !PickNode())
		{
			StopMoving();
			SetWorkerState(EWorkerState::Idle);
		}
		else if (IsInRange(TargetNode.Get()))
		{
			StopMoving();
			GatherTimer = 0.f;
			SetWorkerState(EWorkerState::Gathering);
		}
		else
		{
			MoveTowards(TargetNode.Get());
		}
		break;

	case EWorkerState::Gathering:
		if (!TargetNode.IsValid())
		{
			// Node ran out under us (another worker took the last of it).
			SetWorkerState(Carried.Get(WorkingResource) > 0 ? EWorkerState::Returning : EWorkerState::MovingToNode);
			break;
		}
		GatherTimer += DeltaSeconds * HeroGear::GetGatherSpeed(GetOwningPlayer());
		if (GatherTimer >= GatherSeconds)
		{
			GatherTimer = 0.f;
			const int32 Room = CarryCapacity - Carried.Get(WorkingResource);
			const int32 Taken = TargetNode->Harvest(Room);
			if (WorkingResource == EHeroResource::Wood)
			{
				Carried.Wood += Taken;
			}
			else
			{
				Carried.Stone += Taken;
			}
			SetWorkerState(EWorkerState::Returning);
		}
		break;

	case EWorkerState::Returning:
	{
		UResourceDropOffComponent* DropOff = UResourceDropOffComponent::FindNearest(GetWorld(), GetActorLocation(), TeamId);
		if (!DropOff)
		{
			// No town hall yet: wait with the load.
			StopMoving();
			break;
		}
		if (IsInRange(DropOff->GetOwner()))
		{
			StopMoving();
			Deliver();
			SetWorkerState(bAutoGather ? EWorkerState::MovingToNode : EWorkerState::Idle);
		}
		else
		{
			MoveTowards(DropOff->GetOwner());
		}
		break;
	}
	}
}

bool AHeroWorker::PickNode()
{
	if (TargetNode.IsValid() && !TargetNode->IsDepleted())
	{
		return true;
	}
	// Same resource nearby first; then the same resource anywhere; then whatever is left, so a
	// worker whose patch ran out moves on instead of standing idle.
	UWorld* World = GetWorld();
	AResourceNode* Node = AResourceNode::FindNearest(World, GetActorLocation(), WorkingResource, false, SearchRadius);
	if (!Node)
	{
		Node = AResourceNode::FindNearest(World, GetActorLocation(), WorkingResource, false, UE_BIG_NUMBER);
	}
	if (!Node)
	{
		Node = AResourceNode::FindNearest(World, GetActorLocation(), WorkingResource, true, UE_BIG_NUMBER);
	}
	TargetNode = Node;
	if (Node && Node->GetResourceType() != WorkingResource)
	{
		UE_LOG(LogHeroRTS, Verbose, TEXT("%s: no %s left, switching to %s"), *GetName(),
			*UEnum::GetValueAsString(WorkingResource), *UEnum::GetValueAsString(Node->GetResourceType()));
		WorkingResource = Node->GetResourceType();
	}
	return TargetNode.IsValid();
}

void AHeroWorker::Deliver()
{
	if (Carried.Wood <= 0 && Carried.Stone <= 0)
	{
		return;
	}
	if (AHeroRTSPlayerState* Player = GetOwningPlayer())
	{
		Player->AddResources(Carried);
		Player->RecordGathered(Carried);
	}
	else
	{
		UE_LOG(LogHeroRTS, Warning, TEXT("%s delivered resources but has no owning player on team %d"), *GetName(), TeamId);
	}
	Carried = FResourceAmount();
}

bool AHeroWorker::IsInRange(const AActor* Target) const
{
	if (!Target)
	{
		return false;
	}

	if (const AResourceNode* Node = Cast<AResourceNode>(Target))
	{
		return FVector::Dist2D(GetActorLocation(), Node->GetActorLocation()) <= Node->GetGatherDistance();
	}

	// Measure to the edge of the target's collision, so a wide town hall counts from its walls.
	FVector From = GetActorLocation();
	const FBox Bounds = Target->GetComponentsBoundingBox();
	if (Bounds.IsValid)
	{
		From.Z = Bounds.GetCenter().Z;
		return FMath::Sqrt(Bounds.ComputeSquaredDistanceToPoint(From)) <= InteractRange;
	}
	return FVector::Dist2D(From, Target->GetActorLocation()) <= InteractRange;
}

void AHeroWorker::MoveTowards(const AActor* Target)
{
	if (!Target)
	{
		return;
	}

	AAIController* AI = Cast<AAIController>(GetController());
	if (MoveGoal.Get() != Target)
	{
		MoveGoal = Target;
		bSteerDirectly = true;
		if (AI)
		{
			// Workers on one tree come at it from different sides, so they don't queue behind each other.
			const float Turn = Target->IsA<AResourceNode>() ? (static_cast<int32>(GetUniqueID() % 5) - 2) * 30.f : 0.f;
			FVector Beside;
			const EPathFollowingRequestResult::Type Result =
				HeroNavigation::FindApproachPoint(GetWorld(), GetActorLocation(), Target, 60.f, Beside, Turn)
				? AI->MoveToLocation(Beside, 20.f, /*bStopOnOverlap*/ false)
				: AI->MoveToActor(const_cast<AActor*>(Target), InteractRange * 0.5f, /*bStopOnOverlap*/ true);
			bSteerDirectly = Result == EPathFollowingRequestResult::Failed;
		}
	}
	else if (!bSteerDirectly && AI && AI->GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		// The path ended short of the target (blocked or partial): close the gap directly.
		bSteerDirectly = true;
	}

	if (bSteerDirectly)
	{
		SteerTowards(Target->GetActorLocation());
	}
}

void AHeroWorker::MoveTowardsPoint(const FVector& Goal)
{
	AAIController* AI = Cast<AAIController>(GetController());
	if (!bPointMoveIssued)
	{
		bPointMoveIssued = true;
		bSteerDirectly = true;
		if (AI)
		{
			const EPathFollowingRequestResult::Type Result =
				AI->MoveToLocation(Goal, PointArriveRange * 0.5f, /*bStopOnOverlap*/ true, /*bUsePathfinding*/ true,
					/*bProjectDestinationToNavigation*/ true, /*bCanStrafe*/ false);
			bSteerDirectly = Result == EPathFollowingRequestResult::Failed;
		}
	}
	else if (!bSteerDirectly && AI && AI->GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		bSteerDirectly = true;
	}

	if (bSteerDirectly)
	{
		SteerTowards(Goal);
	}
}

void AHeroWorker::SteerTowards(const FVector& Goal)
{
	// GUESS: without a navmesh (or when a path fails) walk straight at the goal. When that
	// walks into something (a building in the way), sidestep at an angle for a moment so the
	// worker slides around it instead of pushing against the wall forever.
	const FVector ToTarget = (Goal - GetActorLocation()).GetSafeNormal2D();
	const float Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
	FVector Dir = ToTarget;
	if (DetourTime > 0.f)
	{
		DetourTime -= Dt;
		Dir = DetourDir;
	}
	else if (GetVelocity().Size2D() < 30.f)
	{
		StuckTime += Dt;
		if (StuckTime > 0.5f)
		{
			StuckTime = 0.f;
			DetourTime = 1.2f;
			// Keep sliding the same way round, so the worker clears the corner instead of
			// rocking back and forth; give up on that side after a few tries (a dead end).
			if (++DetourCount % 5 == 0)
			{
				DetourSide = -DetourSide;
			}
			DetourDir = ToTarget.RotateAngleAxis(75.f * DetourSide, FVector::UpVector);
			Dir = DetourDir;
		}
	}
	else
	{
		StuckTime = 0.f;
	}
	AddMovementInput(Dir, 1.f);
}

void AHeroWorker::StopMoving()
{
	if (MoveGoal.IsValid() || bSteerDirectly || bPointMoveIssued)
	{
		if (AAIController* AI = Cast<AAIController>(GetController()))
		{
			AI->StopMovement();
		}
	}
	MoveGoal.Reset();
	bSteerDirectly = false;
	bPointMoveIssued = false;
}

void AHeroWorker::SetWorkerState(EWorkerState NewState)
{
	if (WorkerState != NewState)
	{
		WorkerState = NewState;
		// Each leg is a new move; forget the old goal so MoveTowards issues a fresh request.
		MoveGoal.Reset();
		bPointMoveIssued = false;
		DetourCount = 0;
		DetourTime = 0.f;
		StuckTime = 0.f;
	}
}
