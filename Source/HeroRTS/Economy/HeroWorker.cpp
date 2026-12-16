#include "Economy/HeroWorker.h"

#include "AIController.h"
#include "Art/HeroCharacterArtComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Economy/ResourceDropOffComponent.h"
#include "Economy/ResourceNode.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "HeroRTS.h"
#include "Navigation/PathFollowingComponent.h"
#include "Net/UnrealNetwork.h"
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

void AHeroWorker::StepGather(float DeltaSeconds)
{
	switch (WorkerState)
	{
	case EWorkerState::Idle:
		if (Carried.Wood > 0 || Carried.Stone > 0)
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
		GatherTimer += DeltaSeconds;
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
	if (!TargetNode.IsValid() || TargetNode->IsDepleted())
	{
		TargetNode = AResourceNode::FindNearest(GetWorld(), GetActorLocation(), WorkingResource, false, SearchRadius);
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
			const EPathFollowingRequestResult::Type Result =
				AI->MoveToActor(const_cast<AActor*>(Target), InteractRange * 0.5f, /*bStopOnOverlap*/ true);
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
		// GUESS: without a navmesh (or when a path fails) walk straight at the target.
		const FVector ToTarget = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		AddMovementInput(ToTarget, 1.f);
	}
}

void AHeroWorker::StopMoving()
{
	if (MoveGoal.IsValid() || bSteerDirectly)
	{
		if (AAIController* AI = Cast<AAIController>(GetController()))
		{
			AI->StopMovement();
		}
	}
	MoveGoal.Reset();
	bSteerDirectly = false;
}

void AHeroWorker::SetWorkerState(EWorkerState NewState)
{
	if (WorkerState != NewState)
	{
		WorkerState = NewState;
		// Each leg is a new move; forget the old goal so MoveTowards issues a fresh request.
		MoveGoal.Reset();
	}
}
