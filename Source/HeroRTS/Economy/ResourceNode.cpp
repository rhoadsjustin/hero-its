#include "Economy/ResourceNode.h"

#include "AI/NavigationSystemBase.h"
#include "Components/CapsuleComponent.h"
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

	SetNetUpdateFrequency(2.f);

	Ground = CreateDefaultSubobject<USceneComponent>(TEXT("Ground"));
	RootComponent = Ground;

	Trunk = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Trunk"));
	Trunk->SetupAttachment(Ground);
	Trunk->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Trunk->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Trunk->SetCanEverAffectNavigation(true);
	Trunk->bFillCollisionUnderneathForNavmesh = true; // otherwise the hollow inside counts as floor

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Ground);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Mesh->SetCollisionObjectType(ECC_WorldStatic);
	Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Mesh->SetCanEverAffectNavigation(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeMesh.Succeeded())
	{
		PlaceholderMesh = ConeMesh.Object;
		Mesh->SetStaticMesh(PlaceholderMesh);
	}
}

void AResourceNode::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshLook();
}

void AResourceNode::SetResourceType(EHeroResource NewType)
{
	ResourceType = NewType;
	RefreshLook();
}

float AResourceNode::GetGatherDistance() const
{
	return ResourceType == EHeroResource::Wood ? WoodGatherDistance : StoneGatherDistance;
}

void AResourceNode::RefreshLook()
{
	const bool bWood = ResourceType == EHeroResource::Wood;
	const float HalfHeight = bWood ? 150.f : 125.f;
	Trunk->SetCapsuleSize(bWood ? 45.f : 120.f, HalfHeight);
	FNavigationSystem::UpdateComponentData(*Trunk);
	Trunk->SetRelativeLocation(FVector(0.f, 0.f, HalfHeight));

	const TArray<TSoftObjectPtr<UStaticMesh>>& Choices = bWood ? WoodMeshes : StoneMeshes;
	const FVector At = GetActorLocation();
	const int32 Seed = FMath::Abs(FMath::RoundToInt(At.X / 100.f) * 7 + FMath::RoundToInt(At.Y / 100.f) * 13);
	UStaticMesh* Art = Choices.Num() > 0 ? Choices[Seed % Choices.Num()].LoadSynchronous() : nullptr;
	Mesh->SetStaticMesh(Art ? Art : PlaceholderMesh.Get());
	// The models stand on their origin; the engine cone is centred on it.
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, Art ? 0.f : 50.f));
	Mesh->SetRelativeRotation(FRotator(0.f, (Seed * 47) % 360, 0.f));
}

void AResourceNode::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AResourceNode, ResourceType);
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
