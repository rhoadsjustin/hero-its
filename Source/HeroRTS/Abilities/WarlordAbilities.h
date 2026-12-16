#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WarlordAbilities.generated.h"

class AHeroCharacter;

/** Which button activates an ability. Passed as the spec's InputID. */
UENUM(BlueprintType)
enum class EWarlordAbilityInput : uint8
{
	None,
	Attack,
	Block,
	ShieldBash,
	WarCry
};

/**
 * Base for the Warlord's abilities. Predicted locally for responsiveness; hits, damage, stuns and
 * buffs are applied only on the server (HasAuthority), so the server stays the source of truth.
 * Any ability is blocked while the hero is stunned or dead.
 */
UCLASS(Abstract)
class HERORTS_API UWarlordAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UWarlordAbility();

	EWarlordAbilityInput GetInputBinding() const { return InputBinding; }

	virtual const FGameplayTagContainer* GetCooldownTags() const override;
	virtual void ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo) const override;

protected:
	AHeroCharacter* GetHero() const;

	/** Cooldown length from settings. 0 = no cooldown. */
	virtual float GetCooldownSeconds() const { return 0.f; }

	EWarlordAbilityInput InputBinding = EWarlordAbilityInput::None;

	/** The tag that marks this ability as cooling down (empty = no cooldown). */
	FGameplayTagContainer CooldownTags;
};

/**
 * Light combo. Each press is one swing; presses inside the combo window chain into the next hit
 * of the combo, which wraps after the last one. The current weapon (by faction age) sets damage,
 * reach, arc and how many enemies a swing cleaves.
 */
UCLASS()
class HERORTS_API UWarlordAbility_Attack : public UWarlordAbility
{
	GENERATED_BODY()

public:
	UWarlordAbility_Attack();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
		FGameplayTagContainer* OptionalRelevantTags) const override;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};

/** Held block: frontal damage is reduced and the hero walks slower until the button is released. */
UCLASS()
class HERORTS_API UWarlordAbility_Block : public UWarlordAbility
{
	GENERATED_BODY()

public:
	UWarlordAbility_Block();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	UFUNCTION()
	void OnReleased(float TimeHeld);

	float SavedWalkSpeed = 0.f;
};

/** Age 1 ability: a short-range shield strike that damages and stuns what's in front. */
UCLASS()
class HERORTS_API UWarlordAbility_ShieldBash : public UWarlordAbility
{
	GENERATED_BODY()

public:
	UWarlordAbility_ShieldBash();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual float GetCooldownSeconds() const override;
};

/**
 * Unlocked at Age 2: friendly units within the radius deal more damage for a while.
 * Granted by AHeroCharacter when the faction reaches the unlock age, and also checks the age itself.
 */
UCLASS()
class HERORTS_API UWarlordAbility_WarCry : public UWarlordAbility
{
	GENERATED_BODY()

public:
	UWarlordAbility_WarCry();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
		FGameplayTagContainer* OptionalRelevantTags) const override;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	/** Server: buffs every friendly pawn in Candidates within the radius. Returns how many. */
	static int32 BuffFriendlies(AHeroCharacter* Hero, const TArray<AActor*>& Candidates);

protected:
	virtual float GetCooldownSeconds() const override;
};
