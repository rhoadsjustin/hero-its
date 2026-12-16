#include "Economy/ResourceDropOffComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "UObject/UObjectIterator.h"

UResourceDropOffComponent::UResourceDropOffComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UResourceDropOffComponent* UResourceDropOffComponent::FindNearest(const UWorld* World, const FVector& From, uint8 TeamId)
{
	if (!World)
	{
		return nullptr;
	}

	// Milestone 1 has one or two town halls, so a plain scan is fine.
	UResourceDropOffComponent* Best = nullptr;
	double BestDistSq = TNumericLimits<double>::Max();
	for (TObjectIterator<UResourceDropOffComponent> It; It; ++It)
	{
		UResourceDropOffComponent* DropOff = *It;
		AActor* Owner = DropOff ? DropOff->GetOwner() : nullptr;
		if (!IsValid(DropOff) || !IsValid(Owner) || DropOff->GetWorld() != World
			|| !DropOff->IsRegistered() || !DropOff->bAcceptsDeliveries || DropOff->TeamId != TeamId)
		{
			continue;
		}
		const double DistSq = FVector::DistSquared(From, Owner->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = DropOff;
		}
	}
	return Best;
}
