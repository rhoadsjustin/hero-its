#include "Game/HeroRTSPlayerState.h"

#include "Net/UnrealNetwork.h"
#include "Player/HeroPlayerController.h"

AHeroRTSPlayerState::AHeroRTSPlayerState()
{
	// View mode toggles should feel instant for remote clients too.
	SetNetUpdateFrequency(30.f);
}

void AHeroRTSPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AHeroRTSPlayerState, ViewMode);
}

void AHeroRTSPlayerState::SetViewMode(EHeroViewMode NewMode)
{
	if (!HasAuthority() || ViewMode == NewMode)
	{
		return;
	}

	ViewMode = NewMode;
	ForceNetUpdate();

	// OnRep does not run on the server, so the listen-server host is told directly.
	NotifyOwningController();
}

void AHeroRTSPlayerState::OnRep_ViewMode()
{
	NotifyOwningController();
}

void AHeroRTSPlayerState::NotifyOwningController()
{
	if (AHeroPlayerController* PC = Cast<AHeroPlayerController>(GetPlayerController()))
	{
		if (PC->IsLocalController())
		{
			PC->ApplyViewMode(ViewMode);
		}
	}
}
