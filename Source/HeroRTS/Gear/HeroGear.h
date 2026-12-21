#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "HeroGear.generated.h"

class AActor;
class AHeroRTSPlayerState;
class UStaticMesh;

/**
 * Gear a hero can find on the map. Decided 2026-12-21: a small set for V1, half for battle and
 * half for command, that lasts one match. No rarities and no inventory screen: walking over a
 * piece puts it on, and it stays on through hero deaths.
 *
 * The values are bit positions in AHeroRTSPlayerState's replicated gear mask, so only append.
 */
UENUM(BlueprintType)
enum class EHeroGear : uint8
{
	// Battle: the hero itself.
	RuneWhetstone,
	BearhideCloak,
	StormGauntlet,
	// Command: the army and the base.
	JarlsBanner,
	StewardsRing,
	MusterHorn,

	Count UMETA(Hidden)
};

/**
 * Every gear number, editable in Project Settings > Game > Hero Gear and saved to
 * Config/DefaultGame.ini. GUESS: all values are first-pass numbers.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Hero Gear"))
class HERORTS_API UHeroGearSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UHeroGearSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	static const UHeroGearSettings& Get() { return *GetDefault<UHeroGearSettings>(); }

	// --- Battle gear ---

	/** Rune Whetstone: the hero's outgoing damage. */
	UPROPERTY(Config, EditAnywhere, Category = "Battle", meta = (ClampMin = "1"))
	float WhetstoneDamageMultiplier = 1.25f;

	/** Bearhide Cloak: extra maximum health for the hero. */
	UPROPERTY(Config, EditAnywhere, Category = "Battle", meta = (ClampMin = "0"))
	float CloakBonusHealth = 300.f;

	/** Storm Gauntlet: Shield Bash's cooldown (0.6 = ready 40% sooner) and extra stun time. */
	UPROPERTY(Config, EditAnywhere, Category = "Battle", meta = (ClampMin = "0.1", ClampMax = "1"))
	float GauntletBashCooldownScale = 0.6f;

	UPROPERTY(Config, EditAnywhere, Category = "Battle", meta = (ClampMin = "0"))
	float GauntletBonusStunSeconds = 1.f;

	// --- Command gear ---

	/** Jarl's Banner: outgoing damage of the player's soldiers, wherever they are. */
	UPROPERTY(Config, EditAnywhere, Category = "Command", meta = (ClampMin = "1"))
	float BannerUnitDamageMultiplier = 1.2f;

	/** Steward's Ring: how fast the player's workers fill a load. */
	UPROPERTY(Config, EditAnywhere, Category = "Command", meta = (ClampMin = "1"))
	float RingGatherSpeed = 1.4f;

	/** Muster Horn: how fast soldiers and workers train. */
	UPROPERTY(Config, EditAnywhere, Category = "Command", meta = (ClampMin = "1"))
	float HornTrainSpeed = 1.4f;

	// --- Spots and guards ---

	/** Puts gear on the map at match start. */
	UPROPERTY(Config, EditAnywhere, Category = "Spots")
	bool bSpawnGear = true;

	/**
	 * Used only when the map has no actor tagged GearSpot: offsets from the first player start in
	 * cm, X toward the enemy base and Y to its right. Spots without ground are skipped.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Spots")
	TArray<FVector2D> FallbackSpots;

	/** Guards at a normal spot, and at one tagged GearSpotHard (which also gets a champion). */
	UPROPERTY(Config, EditAnywhere, Category = "Spots", meta = (ClampMin = "0"))
	int32 GuardCount = 3;

	UPROPERTY(Config, EditAnywhere, Category = "Spots", meta = (ClampMin = "0"))
	int32 HardGuardCount = 4;

	/** How far from the chest the guards stand, in cm. */
	UPROPERTY(Config, EditAnywhere, Category = "Spots", meta = (ClampMin = "100"))
	float GuardRing = 250.f;

	/** The hero picks gear up within this distance, in cm. */
	UPROPERTY(Config, EditAnywhere, Category = "Spots", meta = (ClampMin = "50"))
	float PickupRadius = 180.f;

	/** XP for killing a guard. Lower than for an enemy soldier, so gear is the reward. */
	UPROPERTY(Config, EditAnywhere, Category = "Spots", meta = (ClampMin = "0"))
	int32 XPForGuard = 10;
};

/** Names, descriptions and effects of the gear. */
namespace HeroGear
{
	constexpr int32 Num = static_cast<int32>(EHeroGear::Count);

	/** Tags the map puts on its gear spots (plain ATargetPoint actors will do). */
	HERORTS_API extern const FName SpotTag;
	HERORTS_API extern const FName HardSpotTag;
	/** Second tag for the spot in front of a base: never the one left empty. */
	HERORTS_API extern const FName HomeSpotTag;

	HERORTS_API FText GetName(EHeroGear Gear);

	/** One line on what it does, with the current numbers. */
	HERORTS_API FText GetDescription(EHeroGear Gear);

	/** Battle gear strengthens the hero; the rest strengthens the army and the base. */
	HERORTS_API bool IsBattleGear(EHeroGear Gear);

	/** The model shown over an opened chest, or null if the art is missing. */
	HERORTS_API UStaticMesh* LoadMesh(EHeroGear Gear);

	/** All the gear in random order, for dealing out to spots without repeats. */
	HERORTS_API TArray<EHeroGear> MakeShuffledDeck(FRandomStream& Random);

	// Effects. Each takes a possibly null player and returns the neutral value without the gear.
	HERORTS_API float GetBonusHealth(const AHeroRTSPlayerState* Player);
	HERORTS_API float GetBashCooldownScale(const AHeroRTSPlayerState* Player);
	HERORTS_API float GetBonusStunSeconds(const AHeroRTSPlayerState* Player);
	HERORTS_API float GetGatherSpeed(const AHeroRTSPlayerState* Player);
	HERORTS_API float GetTrainSpeed(const AHeroRTSPlayerState* Player);

	/** Damage scale for a hero (Rune Whetstone) or a soldier (Jarl's Banner); 1 for anything else. */
	HERORTS_API float GetDamageMultiplier(const AActor* Attacker);
}
