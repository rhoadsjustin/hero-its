#pragma once

#include "CoreMinimal.h"

class AHeroPlayerController;
class UCanvas;

/**
 * Draws the gamepad cursor in command view: a reticle at the centre of the screen, and while A
 * is held, the ground ring that paint select picks units up from. Draws nothing with a mouse or
 * in third person. The HUD calls Draw once per frame.
 */
struct HERORTS_API FCommandCursorDrawer
{
	static void Draw(UCanvas* Canvas, const AHeroPlayerController* PC);

	/** Whether Draw would draw anything for this controller (for tests and the HUD). */
	static bool ShouldDraw(const AHeroPlayerController* PC);
};
