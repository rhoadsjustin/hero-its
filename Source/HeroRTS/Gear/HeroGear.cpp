#include "Gear/HeroGear.h"

#include "Engine/StaticMesh.h"
#include "Game/HeroRTSPlayerState.h"
#include "Hero/HeroCharacter.h"
#include "Units/HeroUnit.h"

#define LOCTEXT_NAMESPACE "HeroGear"

UHeroGearSettings::UHeroGearSettings()
{
	// GUESS: one on each flank between the bases and one behind the first player's woods, clear of
	// the straight line the enemy's waves walk.
	FallbackSpots = { FVector2D(1500.f, 2600.f), FVector2D(1500.f, -2600.f), FVector2D(-3800.f, 0.f) };
}

namespace HeroGear
{
	const FName SpotTag(TEXT("GearSpot"));
	const FName HardSpotTag(TEXT("GearSpotHard"));
	const FName HomeSpotTag(TEXT("GearSpotHome"));

	static int32 Percent(float Multiplier)
	{
		return FMath::RoundToInt((Multiplier - 1.f) * 100.f);
	}

	static bool Has(const AHeroRTSPlayerState* Player, EHeroGear Gear)
	{
		return Player && Player->HasGear(Gear);
	}

	FText GetName(EHeroGear Gear)
	{
		switch (Gear)
		{
		case EHeroGear::RuneWhetstone: return LOCTEXT("RuneWhetstone", "Rune Whetstone");
		case EHeroGear::BearhideCloak: return LOCTEXT("BearhideCloak", "Bearhide Cloak");
		case EHeroGear::StormGauntlet: return LOCTEXT("StormGauntlet", "Storm Gauntlet");
		case EHeroGear::JarlsBanner: return LOCTEXT("JarlsBanner", "Jarl's Banner");
		case EHeroGear::StewardsRing: return LOCTEXT("StewardsRing", "Steward's Ring");
		case EHeroGear::MusterHorn: return LOCTEXT("MusterHorn", "Muster Horn");
		default: return FText::GetEmpty();
		}
	}

	FText GetDescription(EHeroGear Gear)
	{
		const UHeroGearSettings& S = UHeroGearSettings::Get();
		switch (Gear)
		{
		case EHeroGear::RuneWhetstone:
			return FText::Format(LOCTEXT("WhetstoneDesc", "Hero deals {0}% more damage"), Percent(S.WhetstoneDamageMultiplier));
		case EHeroGear::BearhideCloak:
			return FText::Format(LOCTEXT("CloakDesc", "Hero has {0} more health"), FMath::RoundToInt(S.CloakBonusHealth));
		case EHeroGear::StormGauntlet:
			return FText::Format(LOCTEXT("GauntletDesc", "Shield Bash is ready {0}% sooner and stuns {1} s longer"),
				FMath::RoundToInt((1.f - S.GauntletBashCooldownScale) * 100.f), FText::AsNumber(S.GauntletBonusStunSeconds));
		case EHeroGear::JarlsBanner:
			return FText::Format(LOCTEXT("BannerDesc", "Soldiers deal {0}% more damage"), Percent(S.BannerUnitDamageMultiplier));
		case EHeroGear::StewardsRing:
			return FText::Format(LOCTEXT("RingDesc", "Workers gather {0}% faster"), Percent(S.RingGatherSpeed));
		case EHeroGear::MusterHorn:
			return FText::Format(LOCTEXT("HornDesc", "Soldiers and workers train {0}% faster"), Percent(S.HornTrainSpeed));
		default:
			return FText::GetEmpty();
		}
	}

	bool IsBattleGear(EHeroGear Gear)
	{
		return Gear < EHeroGear::JarlsBanner;
	}

	UStaticMesh* LoadMesh(EHeroGear Gear)
	{
		static const TCHAR* const Names[Num] = {
			TEXT("RuneWhetstone"), TEXT("BearhideCloak"), TEXT("StormGauntlet"),
			TEXT("JarlsBanner"), TEXT("StewardsRing"), TEXT("MusterHorn") };
		const int32 Index = static_cast<int32>(Gear);
		if (Index >= Num)
		{
			return nullptr;
		}
		return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
			FString::Printf(TEXT("/Game/Art/Gear/SM_%s.SM_%s"), Names[Index], Names[Index]))).LoadSynchronous();
	}

	TArray<EHeroGear> MakeShuffledDeck(FRandomStream& Random)
	{
		TArray<EHeroGear> Deck;
		for (int32 i = 0; i < Num; ++i)
		{
			Deck.Add(static_cast<EHeroGear>(i));
		}
		for (int32 i = Deck.Num() - 1; i > 0; --i)
		{
			Deck.Swap(i, Random.RandRange(0, i));
		}
		return Deck;
	}

	float GetBonusHealth(const AHeroRTSPlayerState* Player)
	{
		return Has(Player, EHeroGear::BearhideCloak) ? FMath::Max(0.f, UHeroGearSettings::Get().CloakBonusHealth) : 0.f;
	}

	float GetBashCooldownScale(const AHeroRTSPlayerState* Player)
	{
		return Has(Player, EHeroGear::StormGauntlet) ? UHeroGearSettings::Get().GauntletBashCooldownScale : 1.f;
	}

	float GetBonusStunSeconds(const AHeroRTSPlayerState* Player)
	{
		return Has(Player, EHeroGear::StormGauntlet) ? UHeroGearSettings::Get().GauntletBonusStunSeconds : 0.f;
	}

	float GetGatherSpeed(const AHeroRTSPlayerState* Player)
	{
		return Has(Player, EHeroGear::StewardsRing) ? FMath::Max(1.f, UHeroGearSettings::Get().RingGatherSpeed) : 1.f;
	}

	float GetTrainSpeed(const AHeroRTSPlayerState* Player)
	{
		return Has(Player, EHeroGear::MusterHorn) ? FMath::Max(1.f, UHeroGearSettings::Get().HornTrainSpeed) : 1.f;
	}

	float GetDamageMultiplier(const AActor* Attacker)
	{
		if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(Attacker))
		{
			return Has(Hero->GetPlayerState<AHeroRTSPlayerState>(), EHeroGear::RuneWhetstone)
				? UHeroGearSettings::Get().WhetstoneDamageMultiplier : 1.f;
		}
		if (const AHeroUnit* Unit = Cast<AHeroUnit>(Attacker))
		{
			return Has(Unit->GetOwningPlayer(), EHeroGear::JarlsBanner)
				? UHeroGearSettings::Get().BannerUnitDamageMultiplier : 1.f;
		}
		return 1.f;
	}
}

#undef LOCTEXT_NAMESPACE
