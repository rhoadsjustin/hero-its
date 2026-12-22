#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "WarlordCombatLibrary.generated.h"

/**
 * Combat helpers shared by the Warlord's abilities, and two hooks for other pieces:
 *
 * - Team: an actor's team is read from IGenericTeamAgentInterface if it implements it, else from
 *   the AHeroRTSPlayerState of the pawn or of whoever owns/instigated it. Actors with no team
 *   (target dummies, neutral props) are hittable but never count as friends.
 * - Damage dealers (units, towers) should multiply their outgoing damage by
 *   GetOutgoingDamageMultiplier(Self) so War Cry has an effect on them.
 */
UCLASS()
class HERORTS_API UWarlordCombatLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	static constexpr uint8 NoTeam = 255;

	/** The actor's team id, or NoTeam if it has none. */
	UFUNCTION(BlueprintPure, Category = "Warlord|Team")
	static uint8 GetTeamId(const AActor* Actor);

	/** True if both have a team and it is the same one. */
	UFUNCTION(BlueprintPure, Category = "Warlord|Team")
	static bool AreFriendly(const AActor* A, const AActor* B);

	/** True if Target may be hit by Attacker: not itself, not a friend, can be damaged. */
	UFUNCTION(BlueprintPure, Category = "Warlord|Team")
	static bool CanHit(const AActor* Attacker, const AActor* Target);

	/**
	 * Picks who a swing hits from a list of candidates: hittable, inside Range of Origin and
	 * inside the arc around Forward, nearest first, at most MaxTargets.
	 */
	static TArray<AActor*> FilterTargetsInArc(const AActor* Attacker, const TArray<AActor*>& Candidates,
		const FVector& Origin, const FVector& Forward, float Range, float ArcDegrees, int32 MaxTargets);

	/** Overlaps a sphere of Range around the attacker, then applies FilterTargetsInArc. */
	static TArray<AActor*> FindTargetsInArc(const AActor* Attacker, float Range, float ArcDegrees, int32 MaxTargets);

	/** Is the direction from Self to Other inside the frontal arc of Self? */
	static bool IsInFrontArc(const AActor* Self, const FVector& OtherLocation, float ArcDegrees);

	/**
	 * Server: stuns Target for Seconds. Targets with an ability system get the State.Stunned tag;
	 * other characters have their movement switched off for the duration.
	 */
	static void ApplyStun(AActor* Instigator, AActor* Target, float Seconds);

	/** True while Target has a stun from ApplyStun. */
	UFUNCTION(BlueprintPure, Category = "Warlord|Combat")
	static bool IsStunned(const AActor* Target);

	/**
	 * Multiplier for damage this actor deals, from active War Cry buffs and gear (1 without either).
	 * Units and towers should call this on themselves before ApplyDamage.
	 */
	UFUNCTION(BlueprintPure, Category = "Warlord|Combat")
	static float GetOutgoingDamageMultiplier(const AActor* Attacker);

	/**
	 * Scale for damage that DamageCauser deals to a building: the hero's weapon setting
	 * (FWarlordWeaponStats::BuildingDamageMultiplier) when it is a hero, otherwise 1.
	 */
	static float GetBuildingDamageMultiplier(const AActor* DamageCauser);
};
