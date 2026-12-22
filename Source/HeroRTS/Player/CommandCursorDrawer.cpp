#include "Player/CommandCursorDrawer.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Player/HeroPlayerController.h"

bool FCommandCursorDrawer::ShouldDraw(const AHeroPlayerController* PC)
{
	return PC && PC->IsLocalController() && PC->IsInCommandView() && PC->IsUsingGamepad();
}

void FCommandCursorDrawer::Draw(UCanvas* Canvas, const AHeroPlayerController* PC)
{
	if (!Canvas || !ShouldDraw(PC))
	{
		return;
	}

	const float Scale = Canvas->ClipY / 1080.f;
	const FVector2D Centre(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const FLinearColor Color = PC->IsPaintSelecting() ? FLinearColor(0.3f, 0.9f, 1.f, 0.95f) : FLinearColor(1.f, 1.f, 1.f, 0.9f);

	// Crosshair: four short ticks around a gap, readable on a TV.
	const float Gap = 8.f * Scale;
	const float Len = 18.f * Scale;
	const float Thick = 3.f * Scale;
	const FVector2D Dirs[4] = { { 1.f, 0.f }, { -1.f, 0.f }, { 0.f, 1.f }, { 0.f, -1.f } };
	for (const FVector2D& Dir : Dirs)
	{
		FCanvasLineItem Line(Centre + Dir * Gap, Centre + Dir * (Gap + Len));
		Line.SetColor(Color);
		Line.LineThickness = Thick;
		Canvas->DrawItem(Line);
	}

	// Paint select: the ground circle, projected to the screen.
	FHitResult Hit;
	if (PC->IsPaintSelecting() && PC->GetCommandCursorHit(Hit))
	{
		const float Radius = PC->GetPaintSelectRadius();
		constexpr int32 Segments = 32;
		FVector Prev = Canvas->Project(Hit.ImpactPoint + FVector(Radius, 0.f, 5.f));
		for (int32 i = 1; i <= Segments; ++i)
		{
			const float Angle = 2.f * PI * i / Segments;
			const FVector Next = Canvas->Project(Hit.ImpactPoint + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 5.f));
			if (Prev.Z > 0.f && Next.Z > 0.f)
			{
				FCanvasLineItem Line(FVector2D(Prev.X, Prev.Y), FVector2D(Next.X, Next.Y));
				Line.SetColor(Color);
				Line.LineThickness = 2.f * Scale;
				Canvas->DrawItem(Line);
			}
			Prev = Next;
		}
	}
}
