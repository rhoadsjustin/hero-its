#include "Abilities/WarCryBuffComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"

UWarCryBuffComponent::UWarCryBuffComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UWarCryBuffComponent* UWarCryBuffComponent::ApplyTo(AActor* Target, float InMultiplier, float Seconds)
{
	if (!Target || !Target->HasAuthority() || !Target->GetWorld())
	{
		return nullptr;
	}

	UWarCryBuffComponent* Buff = Target->FindComponentByClass<UWarCryBuffComponent>();
	if (!Buff)
	{
		Buff = NewObject<UWarCryBuffComponent>(Target, NAME_None, RF_Transient);
		Buff->RegisterComponent();
	}
	Buff->Multiplier = FMath::Max(1.f, InMultiplier);
	Buff->ExpiresAt = Target->GetWorld()->GetTimeSeconds() + Seconds;
	return Buff;
}

bool UWarCryBuffComponent::IsActive() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < ExpiresAt;
}
