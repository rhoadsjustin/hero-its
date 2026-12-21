#include "UI/HeroCanvas.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/InputDeviceSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/SlateRenderer.h"

namespace
{
	FSlateFontInfo MakeFont(float PixelHeight, bool bBold)
	{
		// Slate font sizes are points at 96 dpi. The canvas silently skips text whose font info has no
		// UFont behind it, so this uses the engine's Roboto asset rather than the Slate core style.
		const float Points = FMath::Max(6, FMath::RoundToInt32(PixelHeight * 0.75f));
		return FSlateFontInfo(GEngine ? GEngine->GetLargeFont() : nullptr, Points, bBold ? TEXT("Bold") : TEXT("Regular"));
	}

	FLinearColor FaceButtonColor(const FString& Key)
	{
		if (Key == TEXT("A")) { return FLinearColor(0.08f, 0.42f, 0.1f); }
		if (Key == TEXT("B")) { return FLinearColor(0.6f, 0.06f, 0.05f); }
		if (Key == TEXT("X")) { return FLinearColor(0.05f, 0.2f, 0.65f); }
		if (Key == TEXT("Y")) { return FLinearColor(0.65f, 0.42f, 0.02f); }
		return FLinearColor(0.02f, 0.022f, 0.03f);
	}
}

FHeroCanvas::FHeroCanvas(UCanvas* InCanvas)
	: Canvas(InCanvas)
{
	if (Canvas && Canvas->ClipY > 0.f)
	{
		Scale = Canvas->ClipY / 1080.f;
		ScreenWidth = Canvas->ClipX / Scale;
	}
}

FVector2D FHeroCanvas::Measure(const FString& Text, float Size, bool bBold) const
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer() || !GEngine)
	{
		return FVector2D(Text.Len() * Size * 0.5f, Size);
	}
	const TSharedRef<FSlateFontMeasure> Fonts = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	return FVector2D(Fonts->Measure(Text, MakeFont(Size * Scale, bBold))) / Scale;
}

FVector2D FHeroCanvas::Label(const FString& Text, float X, float Y, float Size, const FLinearColor& Color, EHeroAlign Align, bool bBold) const
{
	const FVector2D Drawn = Measure(Text, Size, bBold);
	if (!Canvas || Text.IsEmpty())
	{
		return Drawn;
	}
	const float Left = Align == EHeroAlign::Left ? X : Align == EHeroAlign::Centre ? X - Drawn.X * 0.5f : X - Drawn.X;
	FCanvasTextItem Item(FVector2D(FMath::RoundToFloat(Left * Scale), FMath::RoundToFloat(Y * Scale)), FText::FromString(Text),
		MakeFont(Size * Scale, bBold), Color);
	Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.8f * Color.A), FVector2D(FMath::Max(1.f, 2.f * Scale)));
	Canvas->DrawItem(Item);
	return Drawn;
}

void FHeroCanvas::Box(float X, float Y, float W, float H, const FLinearColor& Color) const
{
	if (!Canvas)
	{
		return;
	}
	FCanvasTileItem Item(FVector2D(X, Y) * Scale, FVector2D(W, H) * Scale, Color);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void FHeroCanvas::Outline(float X, float Y, float W, float H, const FLinearColor& Color, float Thickness) const
{
	Box(X, Y, W, Thickness, Color);
	Box(X, Y + H - Thickness, W, Thickness, Color);
	Box(X, Y + Thickness, Thickness, H - 2.f * Thickness, Color);
	Box(X + W - Thickness, Y + Thickness, Thickness, H - 2.f * Thickness, Color);
}

void FHeroCanvas::Bar(float X, float Y, float W, float H, float Fraction, const FLinearColor& Fill) const
{
	const float Edge = FMath::Clamp(H * 0.12f, 1.f, 3.f);
	Box(X, Y, W, H, FLinearColor(0.f, 0.f, 0.f, 0.7f));
	Box(X + Edge, Y + Edge, (W - 2.f * Edge) * FMath::Clamp(Fraction, 0.f, 1.f), H - 2.f * Edge, Fill);
}

float FHeroCanvas::MeasureKeyCap(const FString& Key, float Size) const
{
	return FMath::Max(Measure(Key, Size, true).X + Size * 0.6f, Size * 1.4f);
}

float FHeroCanvas::KeyCap(const FString& Key, float X, float Y, float Size, bool bGamepad) const
{
	const float W = MeasureKeyCap(Key, Size);
	const float H = Size * 1.4f;
	Box(X, Y, W, H, FaceButtonColor(bGamepad ? Key : FString()));
	Outline(X, Y, W, H, FLinearColor(1.f, 1.f, 1.f, 0.55f));
	const FVector2D Text = Measure(Key, Size, true);
	Label(Key, X + W * 0.5f, Y + (H - Text.Y) * 0.5f, Size, FLinearColor::White, EHeroAlign::Centre, true);
	return W;
}

// ---------------------------------------------------------------------------------------------
// Prompts
// ---------------------------------------------------------------------------------------------

bool HeroPrompts::IsUsingGamepad(const APlayerController* PC)
{
	const UInputDeviceSubsystem* Devices = GEngine ? UInputDeviceSubsystem::Get() : nullptr;
	if (Devices && PC)
	{
		const EHardwareDevicePrimaryType Type = Devices->GetMostRecentlyUsedHardwareDevice(PC->GetPlatformUserId()).PrimaryDeviceType;
		if (Type != EHardwareDevicePrimaryType::Unspecified)
		{
			return Type == EHardwareDevicePrimaryType::Gamepad;
		}
	}
	return !PLATFORM_DESKTOP;
}

FString HeroPrompts::Key(EHeroPrompt Prompt, bool bGamepad)
{
	// Matches docs/controls.md.
	switch (Prompt)
	{
	case EHeroPrompt::Attack: return bGamepad ? TEXT("X") : TEXT("Left click");
	case EHeroPrompt::Block: return bGamepad ? TEXT("LT") : TEXT("Right click");
	case EHeroPrompt::ShieldBash: return bGamepad ? TEXT("RB") : TEXT("Q");
	case EHeroPrompt::WarCry: return bGamepad ? TEXT("Y") : TEXT("F");
	case EHeroPrompt::ToggleView: return bGamepad ? TEXT("View") : TEXT("Tab");
	case EHeroPrompt::Pause: return bGamepad ? TEXT("Menu") : TEXT("Esc");
	case EHeroPrompt::Confirm: return bGamepad ? TEXT("A") : TEXT("Enter");
	case EHeroPrompt::Back: return bGamepad ? TEXT("B") : TEXT("Backspace");
	case EHeroPrompt::Select: return bGamepad ? TEXT("A") : TEXT("Left click");
	case EHeroPrompt::Order: return bGamepad ? TEXT("X") : TEXT("Right click");
	case EHeroPrompt::Build: return bGamepad ? TEXT("D-pad up") : TEXT("1 2 3");
	case EHeroPrompt::TrainSoldier: return bGamepad ? TEXT("Y") : TEXT("T");
	case EHeroPrompt::TrainWorker: return bGamepad ? TEXT("D-pad down") : TEXT("V");
	case EHeroPrompt::AdvanceAge: return bGamepad ? TEXT("D-pad right") : TEXT("U");
	case EHeroPrompt::SelectArmy: return bGamepad ? TEXT("LB") : TEXT("Z");
	case EHeroPrompt::IdleWorkers: return bGamepad ? TEXT("D-pad left") : TEXT("X");
	}
	return FString();
}
