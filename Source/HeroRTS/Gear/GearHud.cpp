#include "Gear/GearHud.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "EngineUtils.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Gear/GearCache.h"
#include "Gear/HeroGear.h"

namespace
{
	const FLinearColor BattleColor(1.f, 0.72f, 0.45f);
	const FLinearColor CommandColor(0.6f, 0.9f, 1.f);
	constexpr float NoticeSeconds = 6.f;
	// In third person, chests further than this from the hero are not labelled (cm).
	constexpr float LabelDistance = 2500.f;

	FLinearColor ColorOf(EHeroGear Gear)
	{
		return HeroGear::IsBattleGear(Gear) ? BattleColor : CommandColor;
	}

	enum class EAlign { Left, Centre, Right };

	/** Pixels is the text height on a 1080-line screen; under 26 is hard to read on a TV. */
	void DrawLine(UCanvas* Canvas, const FText& Text, const FVector2D& At, EAlign Align, float Pixels, const FLinearColor& Color)
	{
		UFont* Font = GEngine->GetLargeFont();
		const float Size = Pixels * (Canvas->ClipY / 1080.f) / FMath::Max(1.f, Font->GetMaxCharHeight());
		float W = 0.f;
		float H = 0.f;
		Canvas->TextSize(Font, Text.ToString(), W, H, Size, Size);
		const float X = Align == EAlign::Left ? At.X : (Align == EAlign::Centre ? At.X - W * 0.5f : At.X - W);
		FCanvasTextItem Item(FVector2D(X, At.Y), Text, Font, Color);
		Item.Scale = FVector2D(Size, Size);
		Item.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(Item);
	}
}

void FGearHud::Draw(UCanvas* Canvas, const APlayerController* PC)
{
	const AHeroRTSPlayerState* Player = PC ? PC->GetPlayerState<AHeroRTSPlayerState>() : nullptr;
	const UWorld* World = PC ? PC->GetWorld() : nullptr;
	if (!Canvas || !Player || !World || !GEngine)
	{
		return;
	}
	const float Scale = Canvas->ClipY / 1080.f;

	// What the player holds, down the right edge.
	const TArray<EHeroGear> Held = Player->GetGear();
	const float RowHeight = 76.f * Scale;
	const float Right = Canvas->ClipX - 96.f * Scale; // inside a TV's safe area
	float Y = Canvas->ClipY * 0.5f - RowHeight * Held.Num() * 0.5f;
	for (const EHeroGear Gear : Held)
	{
		DrawLine(Canvas, HeroGear::GetName(Gear), FVector2D(Right, Y), EAlign::Right, 32.f, ColorOf(Gear));
		DrawLine(Canvas, HeroGear::GetDescription(Gear), FVector2D(Right, Y + 34.f * Scale), EAlign::Right, 26.f, FLinearColor(0.9f, 0.9f, 0.9f));
		Y += RowHeight;
	}

	// The latest find, for a few seconds.
	const float Since = World->GetTimeSeconds() - Player->GetLastGearTime();
	if (Held.Contains(Player->GetLastGear()) && Since >= 0.f && Since < NoticeSeconds)
	{
		const EHeroGear Gear = Player->GetLastGear();
		FLinearColor Color = ColorOf(Gear);
		FLinearColor Plain = FLinearColor::White;
		Color.A = Plain.A = FMath::Clamp(NoticeSeconds - Since, 0.f, 1.f);
		const FVector2D At(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.16f);
		DrawLine(Canvas, HeroGear::GetName(Gear), At, EAlign::Centre, 52.f, Color);
		DrawLine(Canvas, HeroGear::GetDescription(Gear), At + FVector2D(0.f, 60.f * Scale), EAlign::Centre, 32.f, Plain);
	}

	// Chests: always labelled from the command view, only nearby ones in third person.
	const bool bCommand = Player->GetViewMode() == EHeroViewMode::Command;
	const APawn* Pawn = PC->GetPawn();
	for (TActorIterator<AGearCache> It(World); It; ++It)
	{
		if (!bCommand && (!Pawn || FVector::Dist2D(Pawn->GetActorLocation(), It->GetActorLocation()) > LabelDistance))
		{
			continue;
		}
		const FVector Screen = Canvas->Project(It->GetActorLocation() + FVector(0.f, 0.f, 260.f));
		if (Screen.Z <= 0.f || Screen.X < 0.f || Screen.X > Canvas->ClipX || Screen.Y < 0.f || Screen.Y > Canvas->ClipY)
		{
			continue;
		}
		const FVector2D At(Screen.X, Screen.Y);
		const bool bShowGear = It->IsOpen() && It->GetGear() != EHeroGear::Count;
		if (bShowGear)
		{
			DrawLine(Canvas, HeroGear::GetName(It->GetGear()), At, EAlign::Centre, 30.f, ColorOf(It->GetGear()));
			DrawLine(Canvas, HeroGear::GetDescription(It->GetGear()), At + FVector2D(0.f, 32.f * Scale), EAlign::Centre, 26.f, FLinearColor::White);
		}
		else
		{
			DrawLine(Canvas, NSLOCTEXT("HeroGear", "Guarded", "Guarded chest"), At, EAlign::Centre, 28.f, FLinearColor(0.95f, 0.85f, 0.55f));
		}
	}
}
