#include "Economy/ResourceHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Buildings/HeroTownHall.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Progression/HeroProgressionComponent.h"
#include "Progression/HeroRTSProgressionSettings.h"
#include "Units/ArmySubsystem.h"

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

FString AResourceHUD::GetStatusText() const
{
	const AHeroRTSPlayerState* PS = BoundPlayerState.Get();
	if (!PS)
	{
		return FString();
	}
	FString Text = FString::Printf(TEXT("Age %d   Hero level %d"), PS->GetFactionAge() == EFactionAge::Age1 ? 1 : 2, PS->GetHeroLevel());
	if (const UHeroProgressionComponent* Progression = UHeroProgressionComponent::Find(PS))
	{
		const int32 Next = Progression->GetXPForNextLevel();
		Text += Next > 0 ? FString::Printf(TEXT(" (XP %d/%d)"), Progression->GetXP(), Next) : FString(TEXT(" (max)"));
	}
	if (const UArmySubsystem* Army = GetWorld() ? GetWorld()->GetSubsystem<UArmySubsystem>() : nullptr)
	{
		Text += FString::Printf(TEXT("   Army %d/%d"), Army->GetArmySize(PS), Army->GetArmyCap(PS));
	}
	Text += FString::Printf(TEXT("   Workers %d"), AHeroTownHall::CountWorkers(GetWorld(), PS->GetTeamId()));
	return Text;
}

FString AResourceHUD::GetCommandHelpText() const
{
	const AHeroRTSPlayerState* PS = BoundPlayerState.Get();
	if (!PS || PS->GetViewMode() != EHeroViewMode::Command)
	{
		return FString();
	}
	FString Text = TEXT("1 Town hall   2 Barracks   3 Tower   T Train soldier   V Train worker");
	if (PS->GetFactionAge() == EFactionAge::Age1)
	{
		const FResourceAmount Cost = GetDefault<UHeroRTSProgressionSettings>()->Age2Cost;
		Text += FString::Printf(TEXT("   U Age 2 (%d wood, %d stone)"), Cost.Wood, Cost.Stone);
	}
	return Text;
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

	FCanvasTextItem Status(FVector2D(24.f * Scale, 52.f * Scale), FText::FromString(GetStatusText()),
		GEngine->GetMediumFont(), FLinearColor(0.9f, 0.9f, 0.9f));
	Status.Scale = FVector2D(Scale, Scale);
	Status.EnableShadow(FLinearColor::Black);
	Canvas->DrawItem(Status);

	const FString Help = GetCommandHelpText();
	if (!Help.IsEmpty())
	{
		FCanvasTextItem HelpItem(FVector2D(24.f * Scale, Canvas->ClipY - 48.f * Scale), FText::FromString(Help),
			GEngine->GetMediumFont(), FLinearColor(1.f, 0.95f, 0.7f));
		HelpItem.Scale = FVector2D(Scale, Scale);
		HelpItem.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(HelpItem);
	}
}
