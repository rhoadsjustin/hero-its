#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Game/HeroRTSTypes.h"
#include "Gear/HeroGear.h"
#include "HeroRTSPlayerState.generated.h"

/**
 * Replicated, per-player state: view mode, resources, faction age, hero level and team.
 * Only the server writes to it; clients react through OnRep functions and the delegates below,
 * which fire on the server and on every client.
 *
 * Shared contract for milestone 1 work: economy adds resources, buildings/units/ages spend them
 * with TrySpend, progression sets age and hero level, and anything that cares listens to the delegates.
 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnHeroRTSPlayerStateChanged, AHeroRTSPlayerState*);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnHeroRTSGearChanged, AHeroRTSPlayerState*, EHeroGear /*Added*/);

UCLASS()
class HERORTS_API AHeroRTSPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AHeroRTSPlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "View Mode")
	EHeroViewMode GetViewMode() const { return ViewMode; }

	/** Server only. Sets the view mode and tells the owning player's controller. */
	void SetViewMode(EHeroViewMode NewMode);

	// --- Resources ---

	UFUNCTION(BlueprintPure, Category = "Resources")
	FResourceAmount GetResources() const { return Resources; }

	UFUNCTION(BlueprintPure, Category = "Resources")
	bool CanAfford(const FResourceAmount& Cost) const { return Cost.CoveredBy(Resources); }

	/** Server only. Adds gathered resources (negative amounts are ignored). */
	void AddResources(const FResourceAmount& Amount);

	/** Server only. Deducts Cost if affordable. Returns false and changes nothing otherwise. */
	bool TrySpend(const FResourceAmount& Cost);

	// --- Faction age and hero level ---

	UFUNCTION(BlueprintPure, Category = "Progression")
	EFactionAge GetFactionAge() const { return FactionAge; }

	/** Server only. */
	void SetFactionAge(EFactionAge NewAge);

	UFUNCTION(BlueprintPure, Category = "Progression")
	int32 GetHeroLevel() const { return HeroLevel; }

	/** Server only. Level starts at 1. */
	void SetHeroLevel(int32 NewLevel);

	// --- Team ---

	/** Which side this player is on. Units and buildings copy it so friend-or-foe checks agree. */
	UFUNCTION(BlueprintPure, Category = "Team")
	uint8 GetTeamId() const { return TeamId; }

	/** Server only. */
	void SetTeamId(uint8 NewTeamId);

	// --- Gear (kept until the match ends, also through hero deaths) ---

	UFUNCTION(BlueprintPure, Category = "Gear")
	bool HasGear(EHeroGear Gear) const { return (GearMask & GearBit(Gear)) != 0; }

	/** Everything the player holds, in enum order. */
	TArray<EHeroGear> GetGear() const;

	/** Server only. Returns false if the player already has it. */
	bool GrantGear(EHeroGear Gear);

	/** The newest piece and the local world time it arrived, for the HUD (Count and -1000 before the first). */
	EHeroGear GetLastGear() const { return LastGear; }
	float GetLastGearTime() const { return LastGearTime; }

	// --- Respawn ---

	/**
	 * Seconds until this player's hero respawns: 0 while alive, -1 when it will not respawn
	 * (town hall gone). Uses server time, so it works on clients.
	 */
	float GetRespawnSecondsLeft() const;

	/** Server only. Server world time of the respawn; -1 = alive, -2 = no respawn left. */
	void SetRespawnTime(float ServerTime);

	// --- Match stats (end-of-match screen) ---

	UFUNCTION(BlueprintPure, Category = "Match")
	FHeroRTSMatchStats GetMatchStats() const { return MatchStats; }

	/** Server only. Bumps the stats; each call adds to one counter. */
	void RecordKill(bool bBuilding);
	void RecordHeroDeath();
	void RecordUnitTrained();
	void RecordUnitLost();
	void RecordGathered(const FResourceAmount& Amount);

	FOnHeroRTSPlayerStateChanged OnResourcesChanged;
	FOnHeroRTSPlayerStateChanged OnFactionAgeChanged;
	FOnHeroRTSPlayerStateChanged OnHeroLevelChanged;
	/** Once per piece gained, on the server and every client. */
	FOnHeroRTSGearChanged OnGearChanged;

protected:
	/**
	 * Replicated to everyone, not just the owner. GUESS: other players (and later the AI)
	 * may want to know an enemy hero is "in command view" and so not steering their hero.
	 */
	UPROPERTY(ReplicatedUsing = OnRep_ViewMode, BlueprintReadOnly, Category = "View Mode")
	EHeroViewMode ViewMode = EHeroViewMode::ThirdPerson;

	UFUNCTION()
	void OnRep_ViewMode();

	UPROPERTY(ReplicatedUsing = OnRep_Resources, BlueprintReadOnly, Category = "Resources")
	FResourceAmount Resources;

	UPROPERTY(ReplicatedUsing = OnRep_FactionAge, BlueprintReadOnly, Category = "Progression")
	EFactionAge FactionAge = EFactionAge::Age1;

	UPROPERTY(ReplicatedUsing = OnRep_HeroLevel, BlueprintReadOnly, Category = "Progression")
	int32 HeroLevel = 1;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Team")
	uint8 TeamId = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Match")
	FHeroRTSMatchStats MatchStats;

	UPROPERTY(Replicated)
	float RespawnServerTime = -1.f;

	/** One bit per EHeroGear. */
	UPROPERTY(ReplicatedUsing = OnRep_GearMask)
	uint8 GearMask = 0;

	UFUNCTION()
	void OnRep_GearMask(uint8 OldMask);

	UFUNCTION()
	void OnRep_Resources() { OnResourcesChanged.Broadcast(this); }

	UFUNCTION()
	void OnRep_FactionAge() { OnFactionAgeChanged.Broadcast(this); }

	UFUNCTION()
	void OnRep_HeroLevel() { OnHeroLevelChanged.Broadcast(this); }

	void NotifyOwningController();

private:
	static constexpr uint8 GearBit(EHeroGear Gear)
	{
		return Gear < EHeroGear::Count ? static_cast<uint8>(1u << static_cast<uint8>(Gear)) : 0;
	}
	static_assert(static_cast<int32>(EHeroGear::Count) <= 8, "GearMask is a uint8");

	void NotifyGearAdded(EHeroGear Gear);

	EHeroGear LastGear = EHeroGear::Count;
	float LastGearTime = -1000.f;
};
