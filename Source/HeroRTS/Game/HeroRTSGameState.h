#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "HeroRTSGameState.generated.h"

/**
 * Replicated, match-wide state that every client may read (match phase, faction town halls,
 * and later the win state). Empty in this first version; it exists so the server-authoritative
 * split is in place from the start.
 */
UCLASS()
class HERORTS_API AHeroRTSGameState : public AGameStateBase
{
	GENERATED_BODY()
};
