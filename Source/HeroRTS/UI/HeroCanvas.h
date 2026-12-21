#pragma once

#include "CoreMinimal.h"

class APlayerController;
class UCanvas;

/** Where a label's X position sits in its text. */
enum class EHeroAlign : uint8
{
	Left,
	Centre,
	Right
};

/**
 * Canvas drawing shared by every HUD panel. Positions and sizes are in pixels of a 1080-line
 * screen and are scaled to the real one, so a panel looks the same at any resolution. Text is
 * rasterised at its final size (not a scaled-up bitmap), which keeps it sharp on a TV.
 *
 * Rules for reading from a sofa: keep inside the safe margins (some TVs crop the edge) and don't
 * go below MinTextSize.
 */
class HERORTS_API FHeroCanvas
{
public:
	explicit FHeroCanvas(UCanvas* InCanvas);

	/** 5% of the screen on each side. */
	static constexpr float SafeX = 96.f;
	static constexpr float SafeY = 54.f;
	/** Text height in 1080p pixels. */
	static constexpr float MinTextSize = 26.f;

	float Width() const { return ScreenWidth; }
	float Height() const { return 1080.f; }
	float GetScale() const { return Scale; }

	FVector2D Measure(const FString& Text, float Size, bool bBold = false) const;

	/** Y is the top of the line. Returns the size drawn. */
	FVector2D Label(const FString& Text, float X, float Y, float Size, const FLinearColor& Color,
		EHeroAlign Align = EHeroAlign::Left, bool bBold = false) const;

	void Box(float X, float Y, float W, float H, const FLinearColor& Color) const;
	void Outline(float X, float Y, float W, float H, const FLinearColor& Color, float Thickness = 2.f) const;

	/** A dark tray with a fill from the left. */
	void Bar(float X, float Y, float W, float H, float Fraction, const FLinearColor& Fill) const;

	/** A key cap: the key's name on a tile. Pad face buttons get their Xbox colour. Returns its width. */
	float KeyCap(const FString& Key, float X, float Y, float Size, bool bGamepad) const;
	float MeasureKeyCap(const FString& Key, float Size) const;

	/** Screen pixels to 1080-line units. */
	FVector2D FromPixels(const FVector2D& Pixels) const { return Pixels / Scale; }

private:
	UCanvas* Canvas = nullptr;
	float Scale = 1.f;
	float ScreenWidth = 1920.f;
};

/** Controls that a prompt can name. */
enum class EHeroPrompt : uint8
{
	Attack,
	Block,
	ShieldBash,
	WarCry,
	ToggleView,
	Pause,
	Confirm,
	Back,
	Select,
	Order,
	Build,
	TrainSoldier,
	TrainWorker,
	AdvanceAge,
	SelectArmy,
	IdleWorkers
};

namespace HeroPrompts
{
	/** Whether the player last touched a gamepad. Consoles start on the pad. */
	HERORTS_API bool IsUsingGamepad(const APlayerController* PC);

	/** The button or key to press, e.g. "X" or "Left click". */
	HERORTS_API FString Key(EHeroPrompt Prompt, bool bGamepad);
}
