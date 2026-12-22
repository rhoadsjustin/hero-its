#pragma once

#include "CoreMinimal.h"
#include "Game/HeroRTSTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "HeroFeedbackSubsystem.generated.h"

class AHeroBurst;
class APlayerController;
class UAudioComponent;
class USoundAttenuation;
class USoundBase;
struct FHeroVitals;

/** Every sound the game makes. The asset is /Game/Audio/S_<name>, see Art/Audio/make_sounds.py. */
UENUM()
enum class EHeroSound : uint8
{
	Swing,
	HitFlesh,
	HitBuilding,
	Blocked,
	UnitDeath,
	HeroDeath,
	ShieldBash,
	WarCry,
	Arrow,
	BuildingPlaced,
	BuildingFalls,
	UnitReady,
	Order,
	Refused,
	GearPickup,
	LevelUp,
	AgeUp,
	Alarm,
	Victory,
	Defeat,
	MenuMove,
	MenuConfirm,
	Wind,
	Count UMETA(Hidden)
};

/** A number floating up from a hit, drawn by the HUD. */
struct FHeroDamageNumber
{
	FVector Location = FVector::ZeroVector;
	float Amount = 0.f;
	/** World time of the hit. */
	double Time = 0.0;
	/** The local player's side took this hit. */
	bool bMine = false;
};

/**
 * Everything the player sees and hears when something happens in the match: chunks, sounds,
 * damage numbers, rumble and alerts. Local and cosmetic only.
 *
 * It watches replicated state (health, level, age, the winner) instead of being called by the
 * rules, so clients get the same feedback as the host and the game code stays free of effects.
 * Moments that leave no trace in the state (a swing, a War Cry, a shot) are reported through the
 * static functions, which do nothing where there is no screen.
 */
UCLASS()
class HERORTS_API UHeroFeedbackSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	static UHeroFeedbackSubsystem* Get(const UObject* WorldContext);

	// --- Moments reported by the game ---

	static void SwingAt(const AActor* Hero);
	static void ShieldBashAt(const AActor* Hero);
	static void WarCryAt(const AActor* Hero, float Radius);
	static void TowerShot(const UObject* WorldContext, const FVector& From, const FVector& To);
	/** A marker where the player sent their selection. Red for an attack, green otherwise. */
	static void OrderMarker(const UObject* WorldContext, const FVector& Location, bool bAttack);
	/** A short line of text on the HUD that explains why something didn't happen, with a sound. */
	static void Notice(const UObject* WorldContext, const FString& Text);

	/** Plays Sound for the local player with no position (menus, alerts). Works while paused. */
	void PlayUISound(EHeroSound Sound);

	// --- For the HUD ---

	const TArray<FHeroDamageNumber>& GetDamageNumbers() const { return DamageNumbers; }

	/** The alert or notice to show now, or empty. bOutUrgent is true for attacks on the player's base. */
	FString GetMessage(bool& bOutUrgent) const;

	/** 1 right after the local hero was hit, fading to 0. */
	float GetHurtAmount() const;

	/** World time Actor last lost health, or a long time ago. Health bars show for a while after. */
	double GetLastHitTime(const AActor* Actor) const;

	static constexpr double DamageNumberSeconds = 0.9;

	/** The asset name of a sound, without its folder. */
	static FString GetSoundName(EHeroSound Sound);

protected:
	struct FTracked
	{
		float Health = 0.f;
		bool bDead = false;
		double LastHitTime = -1000.0;
		uint32 SeenFrame = 0;
	};

	void Observe(AActor* Actor, const FHeroVitals& Vitals);
	void HandleHit(AActor* Actor, const FHeroVitals& Vitals, float Amount);
	void HandleDeath(AActor* Actor, const FHeroVitals& Vitals);
	void WatchPlayer();
	void WatchForAttackers();
	void SetMessage(const FString& Text, bool bUrgent, double Seconds);

	APlayerController* GetLocalPlayer() const;
	uint8 GetLocalTeam() const;
	AHeroBurst* GetBurst();
	void PlayAt(EHeroSound Sound, const FVector& Location, float Volume = 1.f);
	USoundBase* GetSound(EHeroSound Sound);

	UPROPERTY(Transient)
	TArray<TObjectPtr<AHeroBurst>> Bursts;

	UPROPERTY(Transient)
	TMap<EHeroSound, TObjectPtr<USoundBase>> Sounds;

	UPROPERTY(Transient)
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Ambience;

	TMap<TWeakObjectPtr<AActor>, FTracked> Tracked;
	TMap<EHeroSound, double> LastPlayed;
	TArray<FHeroDamageNumber> DamageNumbers;

	FString Message;
	bool bMessageUrgent = false;
	double MessageUntil = -1.0;
	double LastHurtTime = -1000.0;
	double NextAttackAlertTime = 0.0;
	double NextAttackerScanTime = 0.0;

	/** The local player's progress as last seen; -1 before the first look. */
	int32 SeenLevel = -1;
	int32 SeenAge = -1;
	int32 SeenGear = -1;
	int32 SeenWinner = INDEX_NONE;
	uint32 Frame = 0;
};
