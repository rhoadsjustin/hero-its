#pragma once

#include "CoreMinimal.h"

class APlayerController;
class UCanvas;

/**
 * Draws everything about gear on the HUD, in both views: the pieces the player holds (right
 * edge), a notice when one is picked up, and labels over the chests. Called from AResourceHUD.
 */
struct HERORTS_API FGearHud
{
	static void Draw(UCanvas* Canvas, const APlayerController* PC);
};
