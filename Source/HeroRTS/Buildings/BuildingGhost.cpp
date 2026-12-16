#include "Buildings/BuildingGhost.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ABuildingGhost::ABuildingGhost()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetActorEnableCollision(false);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->SetCanEverAffectNavigation(false);
	RootComponent = Mesh;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Mesh->SetStaticMesh(Cube.Object);
	}
	// The engine's basic shape material has a "Color" parameter, enough for a red/green preview
	// until there is a proper translucent ghost material.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BaseMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BaseMaterial.Succeeded())
	{
		Mesh->SetMaterial(0, BaseMaterial.Object);
	}
}

void ABuildingGhost::SetFootprint(const FVector& InExtent)
{
	Extent = InExtent;
	Mesh->SetRelativeScale3D(Extent / 50.f);
}

void ABuildingGhost::SetGroundTransform(const FVector& Ground, float Yaw)
{
	SetActorLocationAndRotation(Ground + FVector(0.f, 0.f, Extent.Z), FRotator(0.f, Yaw, 0.f));
}

void ABuildingGhost::SetValid(bool bValid)
{
	if (ShownValid == static_cast<int8>(bValid))
	{
		return;
	}
	ShownValid = static_cast<int8>(bValid);

	if (!Material)
	{
		Material = Mesh->CreateAndSetMaterialInstanceDynamic(0);
	}
	if (Material)
	{
		Material->SetVectorParameterValue(TEXT("Color"),
			bValid ? FLinearColor(0.1f, 0.9f, 0.2f) : FLinearColor(0.95f, 0.1f, 0.1f));
	}
}
