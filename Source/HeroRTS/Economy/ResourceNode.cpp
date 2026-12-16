#include "Economy/ResourceNode.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

AResourceNode::AResourceNode()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = false;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	// Placeholder art until real trees and rocks exist: a cone reads as a tree, a cube as stone.
	// Blueprints or placed nodes can swap the mesh.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeMesh.Succeeded())
	{
		Mesh->SetStaticMesh(ConeMesh.Object);
	}
}

void AResourceNode::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AResourceNode, Remaining);
}

void AResourceNode::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (HasAuthority() && Remaining <= 0)
	{
		Remaining = StartingAmount > 0
			? StartingAmount
			: (ResourceType == EHeroResource::Wood ? DefaultWoodAmount : DefaultStoneAmount);
	}
}

void AResourceNode::SetRemaining(int32 NewRemaining)
{
	if (HasAuthority())
	{
		Remaining = FMath::Max(0, NewRemaining);
	}
}

int32 AResourceNode::Harvest(int32 Requested)
{
	if (!HasAuthority() || Requested <= 0 || Remaining <= 0)
	{
		return 0;
	}

	const int32 Taken = FMath::Min(Requested, Remaining);
	Remaining -= Taken;
	if (Remaining <= 0)
	{
		Destroy();
	}
	return Taken;
}

AResourceNode* AResourceNode::FindNearest(const UWorld* World, const FVector& From, EHeroResource Type, bool bAnyType, float MaxDistance)
{
	if (!World)
	{
		return nullptr;
	}

	AResourceNode* Best = nullptr;
	double BestDistSq = FMath::Square(static_cast<double>(MaxDistance));
	for (TActorIterator<AResourceNode> It(World); It; ++It)
	{
		AResourceNode* Node = *It;
		if (!IsValid(Node) || Node->IsDepleted() || (!bAnyType && Node->GetResourceType() != Type))
		{
			continue;
		}
		const double DistSq = FVector::DistSquared(From, Node->GetActorLocation());
		if (DistSq <= BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Node;
		}
	}
	return Best;
}
