#pragma once

#include "CoreMinimal.h"
#include "HeroRTSTypes.generated.h"

/** Which of the two views a player is in. Both are modes of the same match. */
UENUM(BlueprintType)
enum class EHeroViewMode : uint8
{
	/** Playing the hero directly, camera behind the hero. */
	ThirdPerson,
	/** Top-down camera for orders, building placement and base management. */
	Command
};
