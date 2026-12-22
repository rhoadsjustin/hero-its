#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Game/HeroRTSTypes.h"
#include "WarlordCombatSettings.generated.h"

class UAnimMontage;
class UStaticMesh;

/** One weapon and shield pair: how its light combo hits and what it looks like. */
USTRUCT(BlueprintType)
struct HERORTS_API FWarlordWeaponStats
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	FText DisplayName;

	/** Damage of each hit in the combo, in order. Its length is the combo length. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	TArray<float> ComboDamage = {40.f, 40.f, 60.f};

	/** Seconds after a swing before the next swing can start. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0.05"))
	float SwingInterval = 0.45f;

	/** If the next swing comes later than this after the last one, the combo starts over. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0.1"))
	float ComboWindow = 1.0f;

	/** Reach from the hero's centre, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "10"))
	float Range = 200.f;

	/** Full width of the swing in degrees, centred on the hero's facing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "1", ClampMax = "360"))
	float ArcDegrees = 90.f;

	/** How many enemies one swing can hit. 1 = single target; higher = cleave. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "1"))
	int32 MaxTargets = 1;

	/**
	 * Damage scale against buildings and town halls. Swords and axes barely dent walls, so the
	 * army does the sieging; the Age 3 warhammer is meant to be the hero's building breaker.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0"))
	float BuildingDamageMultiplier = 0.3f;

	/** Optional art. Empty = the placeholder shape built in code. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TSoftObjectPtr<UStaticMesh> WeaponMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TSoftObjectPtr<UStaticMesh> ShieldMesh;

	/** Optional swing montages, one per combo hit. Played on the hero's skeletal mesh if set. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TArray<TSoftObjectPtr<UAnimMontage>> ComboMontages;
};

/**
 * Every Warlord combat number, editable in Project Settings > Game > Warlord Combat and saved
 * to Config/DefaultGame.ini, so balance changes need no code.
 * GUESS: all values are first-pass numbers chosen without playtesting.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Warlord Combat"))
class HERORTS_API UWarlordCombatSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UWarlordCombatSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** The weapon set for a faction age. */
	const FWarlordWeaponStats& GetWeaponForAge(EFactionAge Age) const;

	static const UWarlordCombatSettings& Get() { return *GetDefault<UWarlordCombatSettings>(); }

	// --- Hero ---

	UPROPERTY(Config, EditAnywhere, Category = "Hero", meta = (ClampMin = "1"))
	float MaxHealth = 1000.f;

	/** Seconds without taking damage before the hero starts to heal. GUESS. */
	UPROPERTY(Config, EditAnywhere, Category = "Hero", meta = (ClampMin = "0"))
	float HealthRegenDelay = 8.f;

	/** Health the hero gets back per second once he does. 0 = no healing. GUESS: 40 s from nearly dead to full. */
	UPROPERTY(Config, EditAnywhere, Category = "Hero", meta = (ClampMin = "0"))
	float HealthRegenPerSecond = 25.f;

	// --- Weapons ---

	/** Age 1: iron sword and round shield. Light, single-target combo. */
	UPROPERTY(Config, EditAnywhere, Category = "Weapons")
	FWarlordWeaponStats Age1Weapon;

	/** Age 2: steel war axe and kite shield. Wider, heavier swings that cleave. */
	UPROPERTY(Config, EditAnywhere, Category = "Weapons")
	FWarlordWeaponStats Age2Weapon;

	/**
	 * Age 3: two-handed warhammer, no shield. Slow, heavy blows with bonus damage to buildings,
	 * so the hero can break walls himself. GUESS: blocking still works (with the haft).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Weapons")
	FWarlordWeaponStats Age3Weapon;

	// --- Block ---

	/** Share of frontal damage that still gets through while blocking (0.2 = 80% blocked). */
	UPROPERTY(Config, EditAnywhere, Category = "Block", meta = (ClampMin = "0", ClampMax = "1"))
	float BlockDamageTaken = 0.2f;

	/** Full width of the guarded front, in degrees. Hits from outside it are not reduced. */
	UPROPERTY(Config, EditAnywhere, Category = "Block", meta = (ClampMin = "1", ClampMax = "360"))
	float BlockArcDegrees = 120.f;

	/** Walk speed multiplier while blocking. */
	UPROPERTY(Config, EditAnywhere, Category = "Block", meta = (ClampMin = "0", ClampMax = "1"))
	float BlockMoveSpeedScale = 0.5f;

	// --- Shield Bash ---

	UPROPERTY(Config, EditAnywhere, Category = "Shield Bash", meta = (ClampMin = "0"))
	float ShieldBashDamage = 25.f;

	UPROPERTY(Config, EditAnywhere, Category = "Shield Bash", meta = (ClampMin = "10"))
	float ShieldBashRange = 160.f;

	UPROPERTY(Config, EditAnywhere, Category = "Shield Bash", meta = (ClampMin = "1", ClampMax = "360"))
	float ShieldBashArcDegrees = 70.f;

	UPROPERTY(Config, EditAnywhere, Category = "Shield Bash", meta = (ClampMin = "1"))
	int32 ShieldBashMaxTargets = 1;

	UPROPERTY(Config, EditAnywhere, Category = "Shield Bash", meta = (ClampMin = "0.1"))
	float ShieldBashStunSeconds = 1.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Shield Bash", meta = (ClampMin = "0"))
	float ShieldBashCooldown = 8.f;

	// --- War Cry ---

	/** The faction age that unlocks War Cry. */
	UPROPERTY(Config, EditAnywhere, Category = "War Cry")
	EFactionAge WarCryUnlockAge = EFactionAge::Age2;

	UPROPERTY(Config, EditAnywhere, Category = "War Cry", meta = (ClampMin = "100"))
	float WarCryRadius = 1200.f;

	/** Outgoing damage multiplier for friendly units in range (1.25 = +25%). */
	UPROPERTY(Config, EditAnywhere, Category = "War Cry", meta = (ClampMin = "1"))
	float WarCryDamageMultiplier = 1.25f;

	UPROPERTY(Config, EditAnywhere, Category = "War Cry", meta = (ClampMin = "0.5"))
	float WarCryDuration = 10.f;

	UPROPERTY(Config, EditAnywhere, Category = "War Cry", meta = (ClampMin = "0"))
	float WarCryCooldown = 30.f;

	/** GUESS: the handoff says War Cry buffs nearby units; whether the Warlord also gets it is open. */
	UPROPERTY(Config, EditAnywhere, Category = "War Cry")
	bool bWarCryBuffsHero = false;
};
