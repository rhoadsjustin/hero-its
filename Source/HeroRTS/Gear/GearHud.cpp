#include "Gear/GearHud.h"

#include "Engine/Canvas.h"
#include "EngineUtils.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Gear/GearCache.h"
#include "Gear/HeroGear.h"
#include "UI/HeroCanvas.h"

namespace
{
	const FLinearColor BattleColor(1.f, 0.72f, 0.45f);
	const FLinearColor CommandColor(0.6f, 0.9f, 1.f);
	const FLinearColor Backing(0.01f, 0.012f, 0.018f, 0.72f);
	// In third person, chests further than this from the hero are not labelled (cm).
	constexpr float LabelDistance = 2500.f;

	FLinearColor ColorOf(EHeroGear Gear)
	{
		return HeroGear::IsBattleGear(Gear) ? BattleColor : CommandColor;
	}
}

void FGearHud::Draw(UCanvas* Canvas, const APlayerController* PC)
{
	const AHeroRTSPlayerState* Player = PC ? PC->GetPlayerState<AHeroRTSPlayerState>() : nullptr;
	const UWorld* World = PC ? PC->GetWorld() : nullptr;
	if (!Canvas || !Player || !World)
	{
		return;
	}
	const FHeroCanvas Draw(Canvas);
	const FLinearColor Plain(0.9f, 0.9f, 0.9f);

	// What the player holds, down the right edge. The pick-up notice is a feedback message.
	const TArray<EHeroGear> Held = Player->GetGear();
	constexpr float RowHeight = 82.f;
	constexpr float Padding = 14.f;
	const float Right = Draw.Width() - FHeroCanvas::SafeX;
	float Y = (Draw.Height() - RowHeight * Held.Num()) * 0.5f;
	for (const EHeroGear Gear : Held)
	{
		const FString Name = HeroGear::GetName(Gear).ToString();
		const FString Description = HeroGear::GetDescription(Gear).ToString();
		const float W = FMath::Max(Draw.Measure(Name, 30.f, true).X, Draw.Measure(Description, FHeroCanvas::MinTextSize).X) + Padding * 2.f;
		Draw.Box(Right - W, Y, W, RowHeight - 6.f, Backing);
		Draw.Label(Name, Right - Padding, Y + 3.f, 30.f, ColorOf(Gear), EHeroAlign::Right, true);
		Draw.Label(Description, Right - Padding, Y + 38.f, FHeroCanvas::MinTextSize, Plain, EHeroAlign::Right);
		Y += RowHeight;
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
		const FVector2D At = Draw.FromPixels(FVector2D(Screen.X, Screen.Y));
		const bool bShowGear = It->IsOpen() && It->GetGear() != EHeroGear::Count;
		if (bShowGear)
		{
			Draw.Label(HeroGear::GetName(It->GetGear()).ToString(), At.X, At.Y, 30.f, ColorOf(It->GetGear()), EHeroAlign::Centre, true);
			Draw.Label(HeroGear::GetDescription(It->GetGear()).ToString(), At.X, At.Y + 34.f, FHeroCanvas::MinTextSize, FLinearColor::White, EHeroAlign::Centre);
		}
		else
		{
			Draw.Label(NSLOCTEXT("HeroGear", "Guarded", "Guarded chest").ToString(), At.X, At.Y, 28.f, FLinearColor(0.95f, 0.85f, 0.55f), EHeroAlign::Centre);
		}
	}
}
