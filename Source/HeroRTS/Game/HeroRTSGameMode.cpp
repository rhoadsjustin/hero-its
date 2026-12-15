#include "Game/HeroRTSGameMode.h"

#include "Economy/ResourceHUD.h"
#include "Game/HeroRTSGameState.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Hero/HeroCharacter.h"
#include "HeroRTS.h"
#include "Player/HeroPlayerController.h"

AHeroRTSGameMode::AHeroRTSGameMode()
{
	DefaultPawnClass = AHeroCharacter::StaticClass();
	PlayerControllerClass = AHeroPlayerController::StaticClass();
	PlayerStateClass = AHeroRTSPlayerState::StaticClass();
	GameStateClass = AHeroRTSGameState::StaticClass();
	HUDClass = AResourceHUD::StaticClass();
}

bool AHeroRTSGameMode::CanChangeViewMode(const AHeroPlayerController* Controller, EHeroViewMode NewMode) const
{
	if (!Controller)
	{
		return false;
	}

	// Command view is centred on the hero when entered, so a hero is required for now.
	return Controller->GetPawn() != nullptr;
}

void AHeroRTSGameMode::OnViewModeChanged(AHeroPlayerController* Controller, EHeroViewMode NewMode)
{
	if (NewMode == EHeroViewMode::Command && bStopHeroOnEnterCommandView && Controller)
	{
		if (AHeroCharacter* Hero = Controller->GetPawn<AHeroCharacter>())
		{
			Hero->GetCharacterMovement()->StopMovementImmediately();
		}
	}

	UE_LOG(LogHeroRTS, Verbose, TEXT("%s switched to %s view"),
		*GetNameSafe(Controller),
		NewMode == EHeroViewMode::Command ? TEXT("command") : TEXT("third-person"));
}
