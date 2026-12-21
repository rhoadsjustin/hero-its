#include "Economy/ResourceHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Buildings/HeroTownHall.h"
#include "Game/HeroRTSGameState.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Progression/HeroProgressionComponent.h"
#include "Progression/HeroRTSProgressionSettings.h"
#include "Player/CommandCursorDrawer.h"
#include "Player/HeroPlayerController.h"
#include "Units/ArmyCommandComponent.h"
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
	FString Text = FString::Printf(TEXT("Age %d   Hero level %d"), static_cast<int32>(PS->GetFactionAge()) + 1, PS->GetHeroLevel());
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
	FString Text = TEXT("1 Town hall   2 Barracks   3 Tower   T Train soldier   V Train worker   Z Army   X Idle workers");
	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	if (PS->GetFactionAge() < Settings->MaxFactionAge)
	{
		const FResourceAmount Cost = Settings->GetCostToAdvanceFrom(PS->GetFactionAge());
		Text += FString::Printf(TEXT("   U Age %d (%d wood, %d stone)"), static_cast<int32>(PS->GetFactionAge()) + 2, Cost.Wood, Cost.Stone);
	}
	return Text;
}

FString AResourceHUD::GetRespawnText(float SecondsLeft, bool bHeroAlive)
{
	if (bHeroAlive)
	{
		return FString();
	}
	if (SecondsLeft < 0.f)
	{
		return TEXT("Your town hall has fallen: no respawn");
	}
	return SecondsLeft > 0.f ? FString::Printf(TEXT("Respawning in %d s"), FMath::CeilToInt(SecondsLeft)) : FString();
}

FString AResourceHUD::FormatMatchClock(float Seconds)
{
	const int32 Total = FMath::Max(0, FMath::FloorToInt(Seconds));
	const int32 Hours = Total / 3600;
	const int32 Minutes = (Total / 60) % 60;
	const int32 Secs = Total % 60;
	return Hours > 0 ? FString::Printf(TEXT("%d:%02d:%02d"), Hours, Minutes, Secs)
		: FString::Printf(TEXT("%d:%02d"), Minutes, Secs);
}

FString AResourceHUD::GetResultTitle(int32 WinningTeam, uint8 MyTeam)
{
	if (WinningTeam == INDEX_NONE)
	{
		return FString();
	}
	return WinningTeam == MyTeam ? TEXT("Victory") : TEXT("Defeat");
}

TArray<FString> AResourceHUD::GetStatsLines(const FHeroRTSMatchStats& Stats, float MatchSeconds)
{
	return {
		FString::Printf(TEXT("Match time %s"), *FormatMatchClock(MatchSeconds)),
		FString::Printf(TEXT("Kills %d   Buildings razed %d   Hero deaths %d"), Stats.Kills, Stats.BuildingsRazed, Stats.HeroDeaths),
		FString::Printf(TEXT("Soldiers trained %d   Soldiers lost %d"), Stats.UnitsTrained, Stats.UnitsLost),
		FString::Printf(TEXT("Gathered %d wood, %d stone"), Stats.Gathered.Wood, Stats.Gathered.Stone),
	};
}

void AResourceHUD::DrawCentrePanel(const FString& Title, const FLinearColor& TitleColor, const TArray<FString>& Lines, const FString& Prompt)
{
	const float Scale = Canvas->ClipY / 1080.f;
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);

	auto DrawCentred = [this, Scale](const FString& Line, UFont* Font, float Y, float TextScale, const FLinearColor& Color)
	{
		float W = 0.f;
		float H = 0.f;
		Canvas->TextSize(Font, Line, W, H, Scale * TextScale, Scale * TextScale);
		FCanvasTextItem Item(FVector2D((Canvas->ClipX - W) * 0.5f, Y), FText::FromString(Line), Font, Color);
		Item.Scale = FVector2D(Scale * TextScale, Scale * TextScale);
		Item.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(Item);
	};

	float Y = Canvas->ClipY * 0.3f;
	DrawCentred(Title, GEngine->GetLargeFont(), Y, 3.f, TitleColor);
	Y += 110.f * Scale;
	for (const FString& Line : Lines)
	{
		DrawCentred(Line, GEngine->GetMediumFont(), Y, 1.2f, FLinearColor(0.92f, 0.92f, 0.92f));
		Y += 34.f * Scale;
	}
	DrawCentred(Prompt, GEngine->GetMediumFont(), Y + 30.f * Scale, 1.2f, FLinearColor(1.f, 0.95f, 0.7f));
}

FString AResourceHUD::GetSelectionText(int32 Units, int32 Workers)
{
	if (Units <= 0 && Workers <= 0)
	{
		return FString();
	}
	TArray<FString> Parts;
	if (Units > 0)
	{
		Parts.Add(FString::Printf(TEXT("%d %s"), Units, Units == 1 ? TEXT("soldier") : TEXT("soldiers")));
	}
	if (Workers > 0)
	{
		Parts.Add(FString::Printf(TEXT("%d %s"), Workers, Workers == 1 ? TEXT("worker") : TEXT("workers")));
	}
	return TEXT("Selected: ") + FString::Join(Parts, TEXT(", "));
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

	// Box select rectangle and what is selected (command view only).
	if (const AHeroPlayerController* HeroPC = Cast<AHeroPlayerController>(PlayerOwner))
	{
		FVector2D A;
		FVector2D B;
		if (HeroPC->GetSelectionBox(A, B))
		{
			const FVector2D Min(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y));
			const FVector2D Size(FMath::Abs(B.X - A.X), FMath::Abs(B.Y - A.Y));
			DrawRect(FLinearColor(0.3f, 0.9f, 1.f, 0.15f), Min.X, Min.Y, Size.X, Size.Y);
			FCanvasBoxItem Box(Min, Size);
			Box.SetColor(FLinearColor(0.3f, 0.9f, 1.f, 0.9f));
			Canvas->DrawItem(Box);
		}
		const FString Selection = HeroPC->IsInCommandView() && HeroPC->GetArmyCommand()
			? GetSelectionText(HeroPC->GetArmyCommand()->GetSelectedUnits().Num(), HeroPC->GetArmyCommand()->GetSelectedWorkers().Num())
			: FString();
		if (!Selection.IsEmpty())
		{
			FCanvasTextItem SelItem(FVector2D(24.f * Scale, Canvas->ClipY - 80.f * Scale), FText::FromString(Selection),
				GEngine->GetMediumFont(), FLinearColor(0.6f, 0.95f, 1.f));
			SelItem.Scale = FVector2D(Scale, Scale);
			SelItem.EnableShadow(FLinearColor::Black);
			Canvas->DrawItem(SelItem);
		}
		FCommandCursorDrawer::Draw(Canvas, HeroPC);
	}

	const FString Help = GetCommandHelpText();
	if (!Help.IsEmpty())
	{
		FCanvasTextItem HelpItem(FVector2D(24.f * Scale, Canvas->ClipY - 48.f * Scale), FText::FromString(Help),
			GEngine->GetMediumFont(), FLinearColor(1.f, 0.95f, 0.7f));
		HelpItem.Scale = FVector2D(Scale, Scale);
		HelpItem.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(HelpItem);
	}

	// Match clock (top right), then the end-of-match or pause panel over everything.
	const AHeroRTSGameState* GS = GetWorld() ? GetWorld()->GetGameState<AHeroRTSGameState>() : nullptr;
	if (!GS)
	{
		return;
	}
	const float Elapsed = GS->GetMatchElapsedSeconds();
	{
		const FString Clock = FormatMatchClock(Elapsed);
		float W = 0.f;
		float H = 0.f;
		Canvas->TextSize(GEngine->GetMediumFont(), Clock, W, H, Scale, Scale);
		FCanvasTextItem ClockItem(FVector2D(Canvas->ClipX - W - 24.f * Scale, 20.f * Scale), FText::FromString(Clock),
			GEngine->GetMediumFont(), FLinearColor::White);
		ClockItem.Scale = FVector2D(Scale, Scale);
		ClockItem.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(ClockItem);
	}

	const AHeroRTSPlayerState* PS = BoundPlayerState.Get();
	const FString Respawn = GetRespawnText(PS->GetRespawnSecondsLeft(), PlayerOwner && PlayerOwner->GetPawn() != nullptr);
	if (!Respawn.IsEmpty() && GS->GetWinningTeam() == INDEX_NONE)
	{
		float W = 0.f;
		float H = 0.f;
		Canvas->TextSize(GEngine->GetLargeFont(), Respawn, W, H, Scale * 1.5f, Scale * 1.5f);
		FCanvasTextItem RespawnItem(FVector2D((Canvas->ClipX - W) * 0.5f, Canvas->ClipY * 0.4f), FText::FromString(Respawn),
			GEngine->GetLargeFont(), FLinearColor(1.f, 0.6f, 0.5f));
		RespawnItem.Scale = FVector2D(Scale * 1.5f, Scale * 1.5f);
		RespawnItem.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(RespawnItem);
	}
	const FString Result = GetResultTitle(GS->GetWinningTeam(), PS->GetTeamId());
	if (!Result.IsEmpty())
	{
		const bool bWon = GS->GetWinningTeam() == PS->GetTeamId();
		DrawCentrePanel(Result, bWon ? FLinearColor(1.f, 0.85f, 0.3f) : FLinearColor(0.9f, 0.3f, 0.25f),
			GetStatsLines(PS->GetMatchStats(), Elapsed), TEXT("Enter / A: play again"));
	}
	else if (PlayerOwner && PlayerOwner->IsPaused())
	{
		DrawCentrePanel(TEXT("Paused"), FLinearColor::White, GetStatsLines(PS->GetMatchStats(), Elapsed),
			TEXT("Esc / Start: resume      Enter / A: restart"));
	}
}
