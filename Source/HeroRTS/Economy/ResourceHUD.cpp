#include "Economy/ResourceHUD.h"

#include "AbilitySystemComponent.h"
#include "Abilities/WarlordCombatSettings.h"
#include "Abilities/WarlordGameplayTags.h"
#include "Art/HeroCharacterArtComponent.h"
#include "Buildings/BuildingPlacementComponent.h"
#include "Buildings/HeroBarracks.h"
#include "Buildings/HeroTower.h"
#include "Buildings/HeroTownHall.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Feedback/HeroFeedbackSubsystem.h"
#include "Feedback/HeroVitals.h"
#include "Game/HeroRTSGameState.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Gear/GearHud.h"
#include "Gear/HeroGear.h"
#include "Hero/HeroCharacter.h"
#include "Player/CommandCursorDrawer.h"
#include "Player/HeroPlayerController.h"
#include "Progression/HeroProgressionComponent.h"
#include "Progression/HeroRTSProgressionSettings.h"
#include "UI/HeroCanvas.h"
#include "UI/HeroMenuComponent.h"
#include "Units/ArmyCommandComponent.h"
#include "Units/ArmySubsystem.h"

namespace
{
	const FLinearColor HudPanel(0.01f, 0.012f, 0.016f, 0.78f);
	const FLinearColor HudText(0.95f, 0.95f, 0.92f);
	const FLinearColor HudMuted(0.72f, 0.72f, 0.7f);
	const FLinearColor HudGold(1.f, 0.74f, 0.22f);
	const FLinearColor HudBad(1.f, 0.25f, 0.18f);
	const FLinearColor HudWood(0.42f, 0.2f, 0.07f);
	const FLinearColor HudStone(0.42f, 0.45f, 0.5f);

	/** Health bars over units stay up this long after a hit. */
	constexpr double BarSeconds = 5.0;

	/** The hero panel's right edge; the ability tiles must stay clear of it. */
	constexpr float HeroPanelWidth = 460.f;
}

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

const AHeroPlayerController* AResourceHUD::GetHeroController() const
{
	return Cast<AHeroPlayerController>(PlayerOwner);
}

bool AResourceHUD::IsInCommandView() const
{
	const AHeroRTSPlayerState* PS = BoundPlayerState.Get();
	return PS && PS->GetViewMode() == EHeroViewMode::Command;
}

bool AResourceHUD::ToScreen(const FHeroCanvas& Draw, const FVector& Location, FVector2D& Out) const
{
	const FVector Projected = Canvas->Project(Location, /*bClampToZeroPlane*/ false);
	Out = Draw.FromPixels(FVector2D(Projected.X, Projected.Y));
	return Projected.Z > 0.f && Out.X > -200.f && Out.X < Draw.Width() + 200.f && Out.Y > -200.f && Out.Y < Draw.Height() + 200.f;
}

// ---------------------------------------------------------------------------------------------
// What to do next
// ---------------------------------------------------------------------------------------------

FString AResourceHUD::GetObjectiveText(const FHeroObjectiveInput& Input, bool bGamepad)
{
	const FString View = HeroPrompts::Key(EHeroPrompt::ToggleView, bGamepad);
	if (Input.bTownHallLost)
	{
		return TEXT("Your town hall is gone. Stay alive: your hero won't come back");
	}
	if (!Input.bEnemyTownHallStanding)
	{
		return TEXT("Kill the enemy hero to win");
	}
	const bool bNeedsBase = !Input.bHasTownHall || !Input.bHasBarracks || Input.ArmySize == 0;
	if (bNeedsBase && !Input.bCommandView)
	{
		const TCHAR* Why = !Input.bHasTownHall ? TEXT("place your town hall")
			: !Input.bHasBarracks ? TEXT("build a barracks") : TEXT("train soldiers");
		return FString::Printf(TEXT("Press %s for command view and %s"), *View, Why);
	}
	if (!Input.bHasTownHall)
	{
		return FString::Printf(TEXT("Place your town hall (%s)"), bGamepad ? *HeroPrompts::Key(EHeroPrompt::Build, true) : TEXT("1"));
	}
	if (!Input.bHasBarracks)
	{
		return FString::Printf(TEXT("Build a barracks (%s)"), bGamepad ? *HeroPrompts::Key(EHeroPrompt::Build, true) : TEXT("2"));
	}
	if (Input.ArmySize == 0)
	{
		return FString::Printf(TEXT("Train soldiers (%s)"), *HeroPrompts::Key(EHeroPrompt::TrainSoldier, bGamepad));
	}
	if (Input.bCanAffordAge)
	{
		const FString Age = HeroPrompts::Key(EHeroPrompt::AdvanceAge, bGamepad);
		return Input.bCommandView ? FString::Printf(TEXT("Advance to the next age (%s)"), *Age)
			: FString::Printf(TEXT("You can afford the next age: %s, then %s"), *View, *Age);
	}
	return TEXT("Grow your army and raze the enemy town hall");
}

FHeroObjectiveInput AResourceHUD::ReadObjectiveInput() const
{
	FHeroObjectiveInput Input;
	const AHeroRTSPlayerState* PS = BoundPlayerState.Get();
	const uint8 Team = PS->GetTeamId();
	Input.bCommandView = IsInCommandView();
	Input.Age = PS->GetFactionAge();
	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	Input.bCanAffordAge = PS->GetFactionAge() < Settings->MaxFactionAge && PS->CanAfford(Settings->GetCostToAdvanceFrom(PS->GetFactionAge()));
	for (TActorIterator<AHeroBarracks> It(GetWorld()); It; ++It)
	{
		Input.bHasBarracks |= It->GetTeamId() == Team && !It->IsDestroyed();
	}
	if (const UArmySubsystem* Army = GetWorld()->GetSubsystem<UArmySubsystem>())
	{
		Input.ArmySize = Army->GetArmySize(PS);
	}
	if (const AHeroRTSGameState* GS = GetWorld()->GetGameState<AHeroRTSGameState>())
	{
		bool bAnyEnemyHall = false;
		bool bAnyEnemyRazed = false;
		for (const FHeroRTSTeamOutcome& Outcome : GS->GetTeamOutcomes())
		{
			if (Outcome.TeamId == Team)
			{
				Input.bHasTownHall = Outcome.TownHallsStanding > 0;
				Input.bTownHallLost = Outcome.IsTownHallRazed();
			}
			else if (!Outcome.bEliminated)
			{
				bAnyEnemyHall |= Outcome.TownHallsStanding > 0;
				bAnyEnemyRazed |= Outcome.IsTownHallRazed();
			}
		}
		Input.bEnemyTownHallStanding = bAnyEnemyHall || !bAnyEnemyRazed;
	}
	return Input;
}

// ---------------------------------------------------------------------------------------------
// Over the world
// ---------------------------------------------------------------------------------------------

void AResourceHUD::DrawWorldBars(const FHeroCanvas& Draw)
{
	const UHeroFeedbackSubsystem* Feedback = UHeroFeedbackSubsystem::Get(this);
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bCommand = IsInCommandView();
	const APawn* Me = PlayerOwner->GetPawn();
	FHeroVitals::ForEach(GetWorld(), [&](AActor* Actor, const FHeroVitals& Vitals)
	{
		if (Vitals.bDead || Vitals.MaxHealth <= 0.f)
		{
			return;
		}
		const bool bMe = Actor == Me;
		const bool bHurt = Vitals.GetFraction() < 0.999f;
		const bool bRecent = Feedback && Now - Feedback->GetLastHitTime(Actor) < BarSeconds;
		// The hero has his own panel in third person. Heroes always show in command view.
		if (bMe ? !bCommand : !(bRecent || (bHurt && bCommand) || (Vitals.bHero && bCommand)))
		{
			return;
		}
		FVector2D At;
		if (!ToScreen(Draw, Actor->GetActorLocation() + FVector(0.f, 0.f, Vitals.HalfHeight + 35.f), At))
		{
			return;
		}
		const float W = Vitals.bBuilding ? 170.f : Vitals.bHero ? 120.f : 72.f;
		const float H = Vitals.bBuilding || Vitals.bHero ? 14.f : 10.f;
		const FLinearColor Fill = UHeroCharacterArtComponent::TeamColor(Vitals.TeamId);
		Draw.Bar(At.X - W * 0.5f, At.Y - H, W, H, Vitals.GetFraction(), Fill);
		if (Vitals.bHero)
		{
			Draw.Label(bMe ? TEXT("You") : TEXT("Enemy hero"), At.X, At.Y - H - 34.f, FHeroCanvas::MinTextSize, HudText, EHeroAlign::Centre, true);
		}
	});
}

void AResourceHUD::DrawDamageNumbers(const FHeroCanvas& Draw)
{
	const UHeroFeedbackSubsystem* Feedback = UHeroFeedbackSubsystem::Get(this);
	if (!Feedback)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	for (const FHeroDamageNumber& Number : Feedback->GetDamageNumbers())
	{
		FVector2D At;
		if (!ToScreen(Draw, Number.Location, At))
		{
			continue;
		}
		const float Alpha = static_cast<float>((Now - Number.Time) / UHeroFeedbackSubsystem::DamageNumberSeconds);
		FLinearColor Color = Number.bMine ? HudBad : FLinearColor(1.f, 0.95f, 0.75f);
		Color.A = 1.f - FMath::Square(Alpha);
		Draw.Label(FString::FromInt(FMath::Max(1, FMath::RoundToInt32(Number.Amount))), At.X, At.Y - 30.f - 60.f * Alpha,
			Number.Amount >= 50.f ? 36.f : 28.f, Color, EHeroAlign::Centre, true);
	}
}

// ---------------------------------------------------------------------------------------------
// Corners
// ---------------------------------------------------------------------------------------------

void AResourceHUD::DrawResources(const FHeroCanvas& Draw)
{
	const AHeroRTSPlayerState* PS = BoundPlayerState.Get();
	const UArmySubsystem* Army = GetWorld()->GetSubsystem<UArmySubsystem>();
	struct FEntry
	{
		FString Name;
		FString Value;
		FLinearColor Swatch;
	};
	const FEntry Entries[] = {
		{ TEXT("Wood"), FString::FromInt(Shown.Wood), HudWood },
		{ TEXT("Stone"), FString::FromInt(Shown.Stone), HudStone },
		{ TEXT("Army"), Army ? FString::Printf(TEXT("%d/%d"), Army->GetArmySize(PS), Army->GetArmyCap(PS)) : FString(), UHeroCharacterArtComponent::TeamColor(PS->GetTeamId()) },
		{ TEXT("Workers"), FString::FromInt(AHeroTownHall::CountWorkers(GetWorld(), PS->GetTeamId())), FLinearColor(0.5f, 0.34f, 0.16f) },
	};
	constexpr float Tile = 158.f;
	const float X = FHeroCanvas::SafeX;
	const float Y = FHeroCanvas::SafeY;
	Draw.Box(X, Y, Tile * UE_ARRAY_COUNT(Entries) + 12.f, 92.f, HudPanel);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Entries); ++Index)
	{
		const float At = X + 16.f + Tile * Index;
		Draw.Box(At, Y + 14.f, 6.f, 64.f, Entries[Index].Swatch);
		Draw.Label(Entries[Index].Name, At + 16.f, Y + 8.f, FHeroCanvas::MinTextSize, HudMuted);
		Draw.Label(Entries[Index].Value, At + 16.f, Y + 40.f, 36.f, HudText, EHeroAlign::Left, true);
	}
}

void AResourceHUD::DrawClockAndObjective(const FHeroCanvas& Draw)
{
	const AHeroRTSPlayerState* PS = BoundPlayerState.Get();
	const AHeroRTSGameState* GS = GetWorld()->GetGameState<AHeroRTSGameState>();
	const float Right = Draw.Width() - FHeroCanvas::SafeX;
	float Y = FHeroCanvas::SafeY;

	const FString Line = FString::Printf(TEXT("Age %d    %s"), static_cast<int32>(PS->GetFactionAge()) + 1,
		*FormatMatchClock(GS ? GS->GetMatchElapsedSeconds() : 0.f));
	const float LineW = Draw.Measure(Line, 32.f, true).X;
	Draw.Box(Right - LineW - 32.f, Y, LineW + 32.f, 52.f, HudPanel);
	Draw.Label(Line, Right - 16.f, Y + 6.f, 32.f, HudText, EHeroAlign::Right, true);
	Y += 60.f;

	const FString Goal = GetObjectiveText(ReadObjectiveInput(), bGamepad);
	const float GoalW = Draw.Measure(Goal, FHeroCanvas::MinTextSize).X;
	Draw.Box(Right - GoalW - 38.f, Y, GoalW + 38.f, 46.f, HudPanel);
	Draw.Box(Right - GoalW - 38.f, Y, 6.f, 46.f, HudGold);
	Draw.Label(Goal, Right - 16.f, Y + 7.f, FHeroCanvas::MinTextSize, HudText, EHeroAlign::Right);
}

void AResourceHUD::DrawHeroPanel(const FHeroCanvas& Draw)
{
	const AHeroRTSPlayerState* PS = BoundPlayerState.Get();
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(PlayerOwner->GetPawn());
	const float X = FHeroCanvas::SafeX;
	const float H = 128.f;
	const float Y = Draw.Height() - FHeroCanvas::SafeY - H;
	Draw.Box(X, Y, HeroPanelWidth, H, HudPanel);

	// Level badge.
	Draw.Box(X + 14.f, Y + 14.f, 84.f, 100.f, FLinearColor(0.12f, 0.09f, 0.03f, 0.9f));
	Draw.Outline(X + 14.f, Y + 14.f, 84.f, 100.f, HudGold);
	Draw.Label(TEXT("Level"), X + 56.f, Y + 18.f, FHeroCanvas::MinTextSize, HudMuted, EHeroAlign::Centre);
	Draw.Label(FString::FromInt(PS->GetHeroLevel()), X + 56.f, Y + 50.f, 46.f, HudGold, EHeroAlign::Centre, true);

	const float BarX = X + 112.f;
	const float BarW = HeroPanelWidth - 126.f;
	const float Health = Hero ? Hero->GetHealth() : 0.f;
	const float MaxHealth = Hero ? Hero->GetMaxHealth() : 0.f;
	const float Fraction = MaxHealth > 0.f ? Health / MaxHealth : 0.f;
	Draw.Bar(BarX, Y + 16.f, BarW, 44.f, Fraction, Fraction < 0.3f ? FLinearColor(0.7f, 0.05f, 0.03f) : FLinearColor(0.08f, 0.45f, 0.1f));
	Draw.Label(Hero ? FString::Printf(TEXT("%d / %d"), FMath::CeilToInt32(Health), FMath::RoundToInt32(MaxHealth)) : FString(TEXT("Fallen")),
		BarX + BarW * 0.5f, Y + 21.f, 28.f, FLinearColor::White, EHeroAlign::Centre, true);

	if (const UHeroProgressionComponent* Progression = UHeroProgressionComponent::Find(PS))
	{
		const int32 Next = Progression->GetXPForNextLevel();
		Draw.Bar(BarX, Y + 68.f, BarW, 12.f, Next > 0 ? static_cast<float>(Progression->GetXP()) / Next : 1.f, HudGold);
		Draw.Label(Next > 0 ? FString::Printf(TEXT("XP %d / %d"), Progression->GetXP(), Next) : FString(TEXT("Highest level")),
			BarX, Y + 84.f, FHeroCanvas::MinTextSize, HudMuted);
	}
}

void AResourceHUD::DrawAbilities(const FHeroCanvas& Draw)
{
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(PlayerOwner->GetPawn());
	const UAbilitySystemComponent* Abilities = Hero ? Hero->GetAbilitySystemComponent() : nullptr;
	if (!Abilities)
	{
		return;
	}
	const UWarlordCombatSettings& Combat = UWarlordCombatSettings::Get();

	auto CooldownLeft = [Abilities](const FGameplayTag& Tag)
	{
		float Left = 0.f;
		const FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(Tag));
		for (const float Seconds : Abilities->GetActiveEffectsTimeRemaining(Query))
		{
			Left = FMath::Max(Left, Seconds);
		}
		return Left;
	};
	struct FTile
	{
		EHeroPrompt Prompt;
		FString Name;
		float Left;
		float Total;
		bool bLocked;
	};
	const bool bBlocking = Abilities->HasMatchingGameplayTag(WarlordTags::State_Blocking);
	const FTile Tiles[] = {
		{ EHeroPrompt::Attack, TEXT("Attack"), 0.f, 0.f, false },
		{ EHeroPrompt::Block, bBlocking ? TEXT("Blocking") : TEXT("Block"), 0.f, 0.f, false },
		{ EHeroPrompt::ShieldBash, TEXT("Shield Bash"), CooldownLeft(WarlordTags::Cooldown_ShieldBash),
			Combat.ShieldBashCooldown * HeroGear::GetBashCooldownScale(BoundPlayerState.Get()), false },
		{ EHeroPrompt::WarCry, TEXT("War Cry"), CooldownLeft(WarlordTags::Cooldown_WarCry), Combat.WarCryCooldown,
			Hero->GetFactionAge() < Combat.WarCryUnlockAge },
	};

	constexpr float W = 186.f;
	constexpr float H = 100.f;
	constexpr float Gap = 12.f;
	const float Total = W * UE_ARRAY_COUNT(Tiles) + Gap * (UE_ARRAY_COUNT(Tiles) - 1);
	// Centred, unless that would run into the hero panel on a narrow screen.
	float X = FMath::Max((Draw.Width() - Total) * 0.5f, FHeroCanvas::SafeX + HeroPanelWidth + 20.f);
	const float Y = Draw.Height() - FHeroCanvas::SafeY - H;
	for (const FTile& Tile : Tiles)
	{
		const bool bReady = !Tile.bLocked && Tile.Left <= 0.f;
		Draw.Box(X, Y, W, H, HudPanel);
		if (Tile.Left > 0.f && Tile.Total > 0.f)
		{
			// Fills up from the bottom as the ability comes back.
			const float Back = FMath::Clamp(1.f - Tile.Left / Tile.Total, 0.f, 1.f);
			Draw.Box(X, Y + H * (1.f - Back), W, H * Back, FLinearColor(0.2f, 0.22f, 0.26f, 0.5f));
		}
		const FString Key = HeroPrompts::Key(Tile.Prompt, bGamepad);
		Draw.KeyCap(Key, X + (W - Draw.MeasureKeyCap(Key, FHeroCanvas::MinTextSize)) * 0.5f, Y + 12.f, FHeroCanvas::MinTextSize, bGamepad);
		const FString Name = Tile.bLocked ? FString(TEXT("Needs Age 2"))
			: Tile.Left > 0.f ? FString::Printf(TEXT("%d s"), FMath::CeilToInt32(Tile.Left)) : Tile.Name;
		Draw.Label(Name, X + W * 0.5f, Y + 58.f, FHeroCanvas::MinTextSize, bReady ? HudText : HudMuted, EHeroAlign::Centre, bReady);
		X += W + Gap;
	}
}

// ---------------------------------------------------------------------------------------------
// Command view
// ---------------------------------------------------------------------------------------------

void AResourceHUD::DrawCommandBar(const FHeroCanvas& Draw)
{
	const AHeroRTSPlayerState* PS = BoundPlayerState.Get();
	struct FCard
	{
		FString Key;
		FString Name;
		FResourceAmount Cost;
		bool bHasCost = true;
	};
	const FString BuildKey = HeroPrompts::Key(EHeroPrompt::Build, true);
	TArray<FCard> Cards;
	Cards.Add({ bGamepad ? BuildKey : TEXT("1"), TEXT("Town hall"), AHeroBuilding::GetCostOf(AHeroTownHall::StaticClass()) });
	Cards.Add({ bGamepad ? BuildKey : TEXT("2"), TEXT("Barracks"), AHeroBuilding::GetCostOf(AHeroBarracks::StaticClass()) });
	Cards.Add({ bGamepad ? BuildKey : TEXT("3"), TEXT("Tower"), AHeroBuilding::GetCostOf(AHeroTower::StaticClass()) });
	Cards.Add({ HeroPrompts::Key(EHeroPrompt::TrainSoldier, bGamepad), TEXT("Soldier"), GetDefault<AHeroBarracks>()->GetUnitCost() });
	Cards.Add({ HeroPrompts::Key(EHeroPrompt::TrainWorker, bGamepad), TEXT("Worker"), GetDefault<AHeroTownHall>()->GetWorkerCost() });
	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	if (PS->GetFactionAge() < Settings->MaxFactionAge)
	{
		Cards.Add({ HeroPrompts::Key(EHeroPrompt::AdvanceAge, bGamepad),
			FString::Printf(TEXT("Age %d"), static_cast<int32>(PS->GetFactionAge()) + 2), Settings->GetCostToAdvanceFrom(PS->GetFactionAge()) });
	}

	constexpr float H = 128.f;
	constexpr float Gap = 10.f;
	const float Left = FHeroCanvas::SafeX + HeroPanelWidth + 20.f;
	const float W = FMath::Min(230.f, (Draw.Width() - FHeroCanvas::SafeX - Left - Gap * (Cards.Num() - 1)) / Cards.Num());
	const float Y = Draw.Height() - FHeroCanvas::SafeY - H;
	float X = Left;
	for (const FCard& Card : Cards)
	{
		const bool bAfford = PS->CanAfford(Card.Cost);
		Draw.Box(X, Y, W, H, HudPanel);
		Draw.KeyCap(Card.Key, X + 10.f, Y + 8.f, FHeroCanvas::MinTextSize, bGamepad);
		Draw.Label(Card.Name, X + 10.f, Y + 50.f, 28.f, bAfford ? HudText : HudMuted, EHeroAlign::Left, true);
		float CostX = X + 10.f;
		for (const TPair<int32, FLinearColor>& Part : { TPair<int32, FLinearColor>(Card.Cost.Wood, HudWood), TPair<int32, FLinearColor>(Card.Cost.Stone, HudStone) })
		{
			if (Part.Key > 0)
			{
				Draw.Box(CostX, Y + 92.f, 16.f, 22.f, Part.Value);
				CostX += 22.f + Draw.Label(FString::FromInt(Part.Key), CostX + 22.f, Y + 86.f, FHeroCanvas::MinTextSize, bAfford ? HudText : HudBad).X + 12.f;
			}
		}
		X += W + Gap;
	}
}

void AResourceHUD::DrawSelection(const FHeroCanvas& Draw)
{
	const AHeroPlayerController* HeroPC = GetHeroController();
	if (!HeroPC)
	{
		return;
	}
	FVector2D A;
	FVector2D B;
	if (HeroPC->GetSelectionBox(A, B))
	{
		const FVector2D Min = Draw.FromPixels(FVector2D::Min(A, B));
		const FVector2D Size = Draw.FromPixels(FVector2D::Max(A, B)) - Min;
		Draw.Box(Min.X, Min.Y, Size.X, Size.Y, FLinearColor(0.3f, 0.9f, 1.f, 0.15f));
		Draw.Outline(Min.X, Min.Y, Size.X, Size.Y, FLinearColor(0.3f, 0.9f, 1.f, 0.9f));
	}
	const UArmyCommandComponent* Army = HeroPC->GetArmyCommand();
	const FString Selection = Army ? GetSelectionText(Army->GetSelectedUnits().Num(), Army->GetSelectedWorkers().Num()) : FString();
	const float Y = Draw.Height() - FHeroCanvas::SafeY - 128.f - 60.f;
	float X = FHeroCanvas::SafeX;
	using FHint = TPair<EHeroPrompt, const TCHAR*>;
	const UBuildingPlacementComponent* Placement = HeroPC->FindComponentByClass<UBuildingPlacementComponent>();
	const bool bPlacing = Placement && Placement->IsPlacing();
	if (bPlacing || Selection.IsEmpty())
	{
		// Placing a building: how to finish. Nothing picked: how to pick something.
		const TArray<FHint> Hints = bPlacing
			? TArray<FHint>{ FHint(EHeroPrompt::Select, TEXT("Place")), FHint(EHeroPrompt::RotateGhost, TEXT("Rotate")), FHint(EHeroPrompt::Cancel, TEXT("Cancel")) }
			: TArray<FHint>{ FHint(EHeroPrompt::Select, TEXT("Select")), FHint(EHeroPrompt::SelectArmy, TEXT("Whole army")), FHint(EHeroPrompt::IdleWorkers, TEXT("Idle workers")) };
		for (const FHint& Hint : Hints)
		{
			X += Draw.KeyCap(HeroPrompts::Key(Hint.Key, bGamepad), X, Y, FHeroCanvas::MinTextSize, bGamepad) + 10.f;
			X += Draw.Label(Hint.Value, X, Y + 2.f, FHeroCanvas::MinTextSize, HudText).X + 28.f;
		}
		return;
	}
	X += Draw.Label(Selection, X, Y, 30.f, FLinearColor(0.6f, 0.95f, 1.f), EHeroAlign::Left, true).X + 28.f;
	X += Draw.KeyCap(HeroPrompts::Key(EHeroPrompt::Order, bGamepad), X, Y, FHeroCanvas::MinTextSize, bGamepad) + 10.f;
	Draw.Label(TEXT("Move, attack or gather"), X, Y + 2.f, FHeroCanvas::MinTextSize, HudText);
}

// ---------------------------------------------------------------------------------------------
// Alerts and damage taken
// ---------------------------------------------------------------------------------------------

void AResourceHUD::DrawAlerts(const FHeroCanvas& Draw)
{
	const UHeroFeedbackSubsystem* Feedback = UHeroFeedbackSubsystem::Get(this);
	bool bUrgent = false;
	const FString Message = Feedback ? Feedback->GetMessage(bUrgent) : FString();
	const float Centre = Draw.Width() * 0.5f;
	if (!Message.IsEmpty())
	{
		const float W = Draw.Measure(Message, 36.f, true).X + 60.f;
		Draw.Box(Centre - W * 0.5f, 172.f, W, 62.f, bUrgent ? FLinearColor(0.2f, 0.01f, 0.005f, 0.88f) : HudPanel);
		Draw.Label(Message, Centre, 180.f, 36.f, bUrgent ? FLinearColor::White : HudGold, EHeroAlign::Centre, true);
	}

	const FString Respawn = GetRespawnText(BoundPlayerState->GetRespawnSecondsLeft(), PlayerOwner->GetPawn() != nullptr);
	if (!Respawn.IsEmpty())
	{
		const float W = Draw.Measure(Respawn, 48.f, true).X + 80.f;
		Draw.Box(Centre - W * 0.5f, 420.f, W, 84.f, HudPanel);
		Draw.Label(Respawn, Centre, 432.f, 48.f, FLinearColor(1.f, 0.6f, 0.5f), EHeroAlign::Centre, true);
	}
}

void AResourceHUD::DrawHurt(const FHeroCanvas& Draw)
{
	const UHeroFeedbackSubsystem* Feedback = UHeroFeedbackSubsystem::Get(this);
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(PlayerOwner->GetPawn());
	if (!Feedback || !Hero || IsInCommandView())
	{
		return;
	}
	float Strength = Feedback->GetHurtAmount() * 0.5f;
	const float Fraction = Hero->GetMaxHealth() > 0.f ? Hero->GetHealth() / Hero->GetMaxHealth() : 1.f;
	if (Fraction > 0.f && Fraction < 0.3f)
	{
		// A slow pulse while close to death.
		Strength = FMath::Max(Strength, 0.2f + 0.12f * FMath::Sin(GetWorld()->GetTimeSeconds() * 5.f));
	}
	if (Strength <= 0.01f)
	{
		return;
	}
	constexpr int32 Steps = 8;
	constexpr float Depth = 14.f;
	for (int32 Index = 0; Index < Steps; ++Index)
	{
		const float In = Depth * Index;
		const FLinearColor Red(0.7f, 0.f, 0.f, Strength * FMath::Square(1.f - static_cast<float>(Index) / Steps));
		Draw.Outline(In, In, Draw.Width() - 2.f * In, Draw.Height() - 2.f * In, Red, Depth);
	}
}

// ---------------------------------------------------------------------------------------------
// Menus
// ---------------------------------------------------------------------------------------------

void AResourceHUD::DrawControls(const FHeroCanvas& Draw, float Top)
{
	using FRow = TPair<EHeroPrompt, const TCHAR*>;
	const TArray<FRow> HeroRows = {
		FRow(EHeroPrompt::Attack, TEXT("Attack")), FRow(EHeroPrompt::Block, TEXT("Block (hold)")),
		FRow(EHeroPrompt::ShieldBash, TEXT("Shield Bash: stuns")), FRow(EHeroPrompt::WarCry, TEXT("War Cry: army hits harder (Age 2)")),
		FRow(EHeroPrompt::ToggleView, TEXT("Command view")), FRow(EHeroPrompt::Pause, TEXT("Pause")),
	};
	const TArray<FRow> CommandRows = {
		FRow(EHeroPrompt::Select, TEXT("Select")), FRow(EHeroPrompt::Order, TEXT("Move, attack, gather, repair")),
		FRow(EHeroPrompt::SelectArmy, TEXT("Select whole army")),
		FRow(EHeroPrompt::SelectGroup, bGamepad ? TEXT("Select all on screen") : TEXT("Select a group")), FRow(EHeroPrompt::IdleWorkers, TEXT("Select idle workers")),
		FRow(EHeroPrompt::Build, TEXT("Build")), FRow(EHeroPrompt::TrainSoldier, TEXT("Train soldier")),
		FRow(EHeroPrompt::TrainWorker, TEXT("Train worker")), FRow(EHeroPrompt::AdvanceAge, TEXT("Next age")),
		FRow(EHeroPrompt::JumpToHero, TEXT("Camera to hero")), FRow(EHeroPrompt::JumpToTownHall, TEXT("Camera to town hall")),
	};
	auto Column = [&](const TCHAR* Title, const TArray<FRow>& Rows, float X)
	{
		Draw.Label(Title, X, Top, 34.f, HudGold, EHeroAlign::Left, true);
		float Y = Top + 60.f;
		for (const FRow& Row : Rows)
		{
			Draw.KeyCap(HeroPrompts::Key(Row.Key, bGamepad), X, Y, FHeroCanvas::MinTextSize, bGamepad);
			Draw.Label(Row.Value, X + 190.f, Y + 2.f, FHeroCanvas::MinTextSize, HudText);
			Y += 42.f;
		}
	};
	Column(TEXT("Your hero"), HeroRows, Draw.Width() * 0.5f - 720.f);
	Column(TEXT("Command view"), CommandRows, Draw.Width() * 0.5f + 60.f);
}

void AResourceHUD::DrawMenu(const FHeroCanvas& Draw, UHeroMenuComponent& Menu)
{
	const AHeroRTSPlayerState* PS = BoundPlayerState.Get();
	const AHeroRTSGameState* GS = GetWorld()->GetGameState<AHeroRTSGameState>();
	const float Centre = Draw.Width() * 0.5f;
	const EHeroMenuScreen Screen = Menu.GetScreen();
	Draw.Box(0.f, 0.f, Draw.Width(), Draw.Height(), FLinearColor(0.f, 0.f, 0.f, Screen == EHeroMenuScreen::Start ? 0.45f : 0.6f));

	FString Title;
	FLinearColor TitleColor = FLinearColor::White;
	TArray<FString> Lines;
	switch (Screen)
	{
	case EHeroMenuScreen::Start:
		Title = TEXT("Hero RTS");
		TitleColor = HudGold;
		Lines = { TEXT("Raze the enemy town hall, then kill their hero."), TEXT("Your own hero comes back only while your town hall stands.") };
		break;
	case EHeroMenuScreen::Pause:
		Title = TEXT("Paused");
		Lines = GetStatsLines(PS->GetMatchStats(), GS ? GS->GetMatchElapsedSeconds() : 0.f);
		break;
	case EHeroMenuScreen::Result:
		Title = GetResultTitle(GS ? GS->GetWinningTeam() : INDEX_NONE, PS->GetTeamId());
		TitleColor = GS && GS->GetWinningTeam() == PS->GetTeamId() ? HudGold : HudBad;
		Lines = GetStatsLines(PS->GetMatchStats(), GS ? GS->GetMatchElapsedSeconds() : 0.f);
		break;
	case EHeroMenuScreen::Controls:
		Title = TEXT("Controls");
		break;
	case EHeroMenuScreen::None:
		return;
	}

	float Y = Screen == EHeroMenuScreen::Controls ? 110.f : 230.f;
	Draw.Label(Title, Centre, Y, 96.f, TitleColor, EHeroAlign::Centre, true);
	Y += 140.f;
	if (Screen == EHeroMenuScreen::Controls)
	{
		DrawControls(Draw, Y);
		Y += 60.f + 52.f * 8 + 40.f;
	}
	for (const FString& Line : Lines)
	{
		Draw.Label(Line, Centre, Y, 30.f, HudText, EHeroAlign::Centre);
		Y += 44.f;
	}
	Y += 40.f;

	constexpr float ItemW = 420.f;
	constexpr float ItemH = 68.f;
	TArray<FBox2D> Rects;
	for (int32 Index = 0; Index < Menu.GetItems().Num(); ++Index)
	{
		const bool bSelected = Index == Menu.GetSelected();
		const float X = Centre - ItemW * 0.5f;
		Draw.Box(X, Y, ItemW, ItemH, bSelected ? FLinearColor(0.2f, 0.11f, 0.015f, 0.95f) : HudPanel);
		if (bSelected)
		{
			Draw.Outline(X, Y, ItemW, ItemH, HudGold, 3.f);
		}
		Draw.Label(UHeroMenuComponent::GetItemLabel(Menu.GetItems()[Index]), Centre, Y + 12.f, 34.f, bSelected ? FLinearColor::White : HudMuted, EHeroAlign::Centre, bSelected);
		Rects.Add(FBox2D(FVector2D(X, Y) * Draw.GetScale(), FVector2D(X + ItemW, Y + ItemH) * Draw.GetScale()));
		Y += ItemH + 14.f;
	}
	Menu.SetItemRects(Rects);

	const FString Confirm = HeroPrompts::Key(EHeroPrompt::Confirm, bGamepad);
	const float HintY = Draw.Height() - FHeroCanvas::SafeY - 40.f;
	const float KeyW = Draw.MeasureKeyCap(Confirm, FHeroCanvas::MinTextSize);
	Draw.KeyCap(Confirm, Centre - KeyW - 6.f, HintY, FHeroCanvas::MinTextSize, bGamepad);
	Draw.Label(TEXT("Select"), Centre + 6.f, HintY + 2.f, FHeroCanvas::MinTextSize, HudText);
}

// ---------------------------------------------------------------------------------------------
// The frame
// ---------------------------------------------------------------------------------------------

void AResourceHUD::DrawHUD()
{
	Super::DrawHUD();

	// The player state replicates in after the HUD is created on clients, so bind lazily.
	if (!BoundPlayerState.IsValid() && PlayerOwner)
	{
		BindToPlayerState(PlayerOwner->GetPlayerState<AHeroRTSPlayerState>());
	}
	if (!Canvas || !BoundPlayerState.IsValid() || !PlayerOwner || !GetWorld())
	{
		return;
	}

	bGamepad = GetHeroController() ? GetHeroController()->IsUsingGamepad() : !PLATFORM_DESKTOP;
	const FHeroCanvas Draw(Canvas);

	// A menu replaces the match panels, so nothing competes with it.
	UHeroMenuComponent* Menu = GetHeroController() ? GetHeroController()->GetMenu() : nullptr;
	if (Menu && Menu->IsOpen())
	{
		DrawMenu(Draw, *Menu);
		return;
	}

	DrawHurt(Draw);
	DrawWorldBars(Draw);
	DrawDamageNumbers(Draw);
	DrawResources(Draw);
	DrawClockAndObjective(Draw);
	DrawHeroPanel(Draw);
	if (IsInCommandView())
	{
		DrawCommandBar(Draw);
		DrawSelection(Draw);
		FCommandCursorDrawer::Draw(Canvas, GetHeroController());
	}
	else
	{
		DrawAbilities(Draw);
	}
	FGearHud::Draw(Canvas, PlayerOwner);
	DrawAlerts(Draw);
}
