#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ResourceDropOffComponent.generated.h"

/**
 * Marks an actor as a place workers deliver resources to. The town hall (Buildings/) adds one
 * and sets its TeamId to its owner's team; workers only deliver to drop-offs of their own team.
 */
UCLASS(ClassGroup = (Economy), meta = (BlueprintSpawnableComponent))
class HERORTS_API UResourceDropOffComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UResourceDropOffComponent();

	UFUNCTION(BlueprintPure, Category = "Economy")
	uint8 GetTeamId() const { return TeamId; }

	UFUNCTION(BlueprintCallable, Category = "Economy")
	void SetTeamId(uint8 NewTeamId) { TeamId = NewTeamId; }

	/** Off when the building is razed (rubble stays but takes no deliveries). */
	UFUNCTION(BlueprintCallable, Category = "Economy")
	void SetAcceptsDeliveries(bool bAccepts) { bAcceptsDeliveries = bAccepts; }

	UFUNCTION(BlueprintPure, Category = "Economy")
	bool AcceptsDeliveries() const { return bAcceptsDeliveries; }

	/** Nearest accepting drop-off of TeamId in World, or null. */
	static UResourceDropOffComponent* FindNearest(const UWorld* World, const FVector& From, uint8 TeamId);

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy")
	uint8 TeamId = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy")
	bool bAcceptsDeliveries = true;
};
