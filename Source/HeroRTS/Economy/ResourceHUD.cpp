#include "Economy/ResourceHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/PlayerController.h"

void AResourceHUD::BindToPlayerState(AHeroRTSPlayerState* PlayerState)
{
	if (BoundPlayerState.Get() == PlayerState)
	{
		return;
	}
	Unbind();
	if (PlayerState)
	{
		BoundPlayerState = PlayerState;
		ResourcesChangedHandle = PlayerState->OnResourcesChanged.AddUObject(this, &AResourceHUD::HandleResourcesChanged);
		Shown = PlayerState->GetResources();
	}
}

void AResourceHUD::HandleResourcesChanged(AHeroRTSPlayerState* PlayerState)
{
	if (PlayerState)
	{
		Shown = PlayerState->GetResources();
	}
}

void AResourceHUD::Unbind()
{
	if (AHeroRTSPlayerState* Old = BoundPlayerState.Get())
	{
		Old->OnResourcesChanged.Remove(ResourcesChangedHandle);
	}
	BoundPlayerState.Reset();
	ResourcesChangedHandle.Reset();
}

void AResourceHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Unbind();
	Super::EndPlay(EndPlayReason);
}

FString AResourceHUD::GetCountsText() const
{
	return FString::Printf(TEXT("Wood %d   Stone %d"), Shown.Wood, Shown.Stone);
}

void AResourceHUD::DrawHUD()
{
	Super::DrawHUD();

	// The player state replicates in after the HUD is created on clients, so bind lazily.
	if (!BoundPlayerState.IsValid() && PlayerOwner)
	{
		BindToPlayerState(PlayerOwner->GetPlayerState<AHeroRTSPlayerState>());
	}
	if (!Canvas || !BoundPlayerState.IsValid())
	{
		return;
	}

	const float Scale = Canvas->ClipY / 1080.f;
	FCanvasTextItem Text(FVector2D(24.f * Scale, 20.f * Scale), FText::FromString(GetCountsText()),
		GEngine->GetLargeFont(), FLinearColor::White);
	Text.Scale = FVector2D(Scale, Scale);
	Text.EnableShadow(FLinearColor::Black);
	Canvas->DrawItem(Text);
}
