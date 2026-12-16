#include "Abilities/WarlordStunComponent.h"

#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

UWarlordStunComponent::UWarlordStunComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UWarlordStunComponent* UWarlordStunComponent::ApplyTo(AActor* Target, float Seconds)
{
	if (!Target || !Target->HasAuthority() || !Target->GetWorld() || Seconds <= 0.f)
	{
		return nullptr;
	}

	UWarlordStunComponent* Stun = Target->FindComponentByClass<UWarlordStunComponent>();
	if (!Stun)
	{
		Stun = NewObject<UWarlordStunComponent>(Target, NAME_None, RF_Transient);
		Stun->RegisterComponent();
	}

	UWorld* World = Target->GetWorld();
	const double NewEnd = World->GetTimeSeconds() + Seconds;
	if (NewEnd <= Stun->ExpiresAt)
	{
		return Stun;
	}
	Stun->ExpiresAt = NewEnd;

	if (ACharacter* Character = Cast<ACharacter>(Target))
	{
		if (AController* Controller = Character->GetController())
		{
			Controller->StopMovement();
		}
		Character->GetCharacterMovement()->DisableMovement();
	}

	World->GetTimerManager().SetTimer(Stun->EndTimer, Stun, &UWarlordStunComponent::EndStun,
		static_cast<float>(NewEnd - World->GetTimeSeconds()), false);
	return Stun;
}

bool UWarlordStunComponent::IsStunned() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < ExpiresAt;
}

void UWarlordStunComponent::EndStun()
{
	ExpiresAt = 0.0;
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		Character->GetCharacterMovement()->SetDefaultMovementMode();
	}
}
