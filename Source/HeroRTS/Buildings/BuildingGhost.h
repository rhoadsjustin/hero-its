#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BuildingGhost.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * The see-through preview that follows the cursor in command view. Local only: never replicated,
 * never collides. Green where the building can go, red where it cannot.
 */
UCLASS(NotPlaceable, Transient)
class HERORTS_API ABuildingGhost : public AActor
{
	GENERATED_BODY()

public:
	ABuildingGhost();

	/** Sizes the preview to a footprint half-extent, in cm. */
	void SetFootprint(const FVector& Extent);

	/** Moves the preview so its base sits on Ground. */
	void SetGroundTransform(const FVector& Ground, float Yaw);

	void SetValid(bool bValid);

protected:
	UPROPERTY(VisibleAnywhere, Category = "Ghost")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	FVector Extent = FVector(100.f);
	int8 ShownValid = -1;
};
