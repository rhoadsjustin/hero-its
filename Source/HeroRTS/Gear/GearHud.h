#pragma once

#include "CoreMinimal.h"

class APlayerController;
class UCanvas;

/**
 * Draws everything about gear on the HUD, in both views: the pieces the player holds (right
 * edge) and labels over the chests. Called from AResourceHUD. UHeroFeedbackSubsystem announces
 * a new piece.
 */
struct HERORTS_API FGearHud
{
	static void Draw(UCanvas* Canvas, const APlayerController* PC);
};
