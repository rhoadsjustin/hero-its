#include "Abilities/WarlordAbilities.h"

#include "AbilitySystemComponent.h"
#include "Abilities/Tasks/AbilityTask_WaitInputRelease.h"
#include "Abilities/WarCryBuffComponent.h"
#include "Abilities/WarlordCombatLibrary.h"
#include "Abilities/WarlordCombatSettings.h"
#include "Abilities/WarlordEffects.h"
#include "Abilities/WarlordGameplayTags.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Game/HeroRTSPlayerState.h"
#include "Gear/HeroGear.h"
#include "Hero/HeroCharacter.h"
#include "Kismet/GameplayStatics.h"

// ---------------------------------------------------------------------------------------------
// Base
// ---------------------------------------------------------------------------------------------

UWarlordAbility::UWarlordAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	ActivationBlockedTags.AddTag(WarlordTags::State_Stunned);
	ActivationBlockedTags.AddTag(WarlordTags::State_Dead);
	CooldownGameplayEffectClass = UWarlordCooldownEffect::StaticClass();
}

AHeroCharacter* UWarlordAbility::GetHero() const
{
	return Cast<AHeroCharacter>(GetAvatarActorFromActorInfo());
}

const FGameplayTagContainer* UWarlordAbility::GetCooldownTags() const
{
	return CooldownTags.IsEmpty() ? nullptr : &CooldownTags;
}

void UWarlordAbility::ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo) const
{
	const float Seconds = GetCooldownSeconds();
	if (CooldownTags.IsEmpty() || Seconds <= 0.f)
	{
		return;
	}
	FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(Handle, ActorInfo, ActivationInfo,
		CooldownGameplayEffectClass, GetAbilityLevel(Handle, ActorInfo));
	if (Spec.IsValid())
	{
		Spec.Data->DynamicGrantedTags.AppendTags(CooldownTags);
		Spec.Data->SetSetByCallerMagnitude(WarlordTags::SetByCaller_Duration, Seconds);
		ApplyGameplayEffectSpecToOwner(Handle, ActorInfo, ActivationInfo, Spec);
	}
}

// ---------------------------------------------------------------------------------------------
// Attack
// ---------------------------------------------------------------------------------------------

UWarlordAbility_Attack::UWarlordAbility_Attack()
{
	InputBinding = EWarlordAbilityInput::Attack;
	SetAssetTags(FGameplayTagContainer(WarlordTags::Ability_Attack));
	ActivationBlockedTags.AddTag(WarlordTags::State_Blocking);
}

bool UWarlordAbility_Attack::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	const AHeroCharacter* Hero = ActorInfo ? Cast<AHeroCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	return Hero && Hero->CanStartSwing();
}

void UWarlordAbility_Attack::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	AHeroCharacter* Hero = GetHero();
	if (!Hero || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	const FWarlordWeaponStats& Weapon = Hero->GetCurrentWeaponStats();
	const int32 ComboIndex = Hero->StartSwing();

	if (HasAuthority(&ActivationInfo) && Weapon.ComboDamage.IsValidIndex(ComboIndex))
	{
		const float Damage = Weapon.ComboDamage[ComboIndex] * UWarlordCombatLibrary::GetOutgoingDamageMultiplier(Hero);
		const TArray<AActor*> Targets = UWarlordCombatLibrary::FindTargetsInArc(Hero, Weapon.Range, Weapon.ArcDegrees, Weapon.MaxTargets);
		for (AActor* Target : Targets)
		{
			UGameplayStatics::ApplyDamage(Target, Damage, Hero->GetController(), Hero, UDamageType::StaticClass());
		}
		Hero->NotifySwingHit(ComboIndex, Targets.Num());
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ---------------------------------------------------------------------------------------------
// Block
// ---------------------------------------------------------------------------------------------

UWarlordAbility_Block::UWarlordAbility_Block()
{
	InputBinding = EWarlordAbilityInput::Block;
	SetAssetTags(FGameplayTagContainer(WarlordTags::Ability_Block));
	ActivationOwnedTags.AddTag(WarlordTags::State_Blocking);
}

void UWarlordAbility_Block::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	AHeroCharacter* Hero = GetHero();
	if (!Hero || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	SavedWalkSpeed = Move->MaxWalkSpeed;
	Move->MaxWalkSpeed = SavedWalkSpeed * UWarlordCombatSettings::Get().BlockMoveSpeedScale;

	// Ends when the button comes up. Without a button (AI or tests) it lasts until cancelled.
	if (UAbilityTask_WaitInputRelease* Wait = UAbilityTask_WaitInputRelease::WaitInputRelease(this, false))
	{
		Wait->OnRelease.AddDynamic(this, &UWarlordAbility_Block::OnReleased);
		Wait->ReadyForActivation();
	}
}

void UWarlordAbility_Block::OnReleased(float TimeHeld)
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UWarlordAbility_Block::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (AHeroCharacter* Hero = GetHero())
	{
		if (SavedWalkSpeed > 0.f)
		{
			Hero->GetCharacterMovement()->MaxWalkSpeed = SavedWalkSpeed;
			SavedWalkSpeed = 0.f;
		}
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ---------------------------------------------------------------------------------------------
// Shield Bash
// ---------------------------------------------------------------------------------------------

UWarlordAbility_ShieldBash::UWarlordAbility_ShieldBash()
{
	InputBinding = EWarlordAbilityInput::ShieldBash;
	SetAssetTags(FGameplayTagContainer(WarlordTags::Ability_ShieldBash));
	CooldownTags.AddTag(WarlordTags::Cooldown_ShieldBash);
	// Bashing out of a block is allowed and ends the block.
	CancelAbilitiesWithTag.AddTag(WarlordTags::Ability_Block);
}

float UWarlordAbility_ShieldBash::GetCooldownSeconds() const
{
	// No actor info on the class default object, which UI code may ask.
	const AHeroCharacter* Hero = CurrentActorInfo ? GetHero() : nullptr;
	return UWarlordCombatSettings::Get().ShieldBashCooldown
		* HeroGear::GetBashCooldownScale(Hero ? Hero->GetPlayerState<AHeroRTSPlayerState>() : nullptr);
}

void UWarlordAbility_ShieldBash::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	AHeroCharacter* Hero = GetHero();
	if (!Hero || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	Hero->PlayShieldBashCosmetic();

	if (HasAuthority(&ActivationInfo))
	{
		const UWarlordCombatSettings& Settings = UWarlordCombatSettings::Get();
		const TArray<AActor*> Targets = UWarlordCombatLibrary::FindTargetsInArc(Hero, Settings.ShieldBashRange,
			Settings.ShieldBashArcDegrees, Settings.ShieldBashMaxTargets);
		const float Damage = Settings.ShieldBashDamage * UWarlordCombatLibrary::GetOutgoingDamageMultiplier(Hero);
		const float StunSeconds = Settings.ShieldBashStunSeconds
			+ HeroGear::GetBonusStunSeconds(Hero->GetPlayerState<AHeroRTSPlayerState>());
		for (AActor* Target : Targets)
		{
			UWarlordCombatLibrary::ApplyStun(Hero, Target, StunSeconds);
			if (Damage > 0.f)
			{
				UGameplayStatics::ApplyDamage(Target, Damage, Hero->GetController(), Hero, UDamageType::StaticClass());
			}
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ---------------------------------------------------------------------------------------------
// War Cry
// ---------------------------------------------------------------------------------------------

UWarlordAbility_WarCry::UWarlordAbility_WarCry()
{
	InputBinding = EWarlordAbilityInput::WarCry;
	SetAssetTags(FGameplayTagContainer(WarlordTags::Ability_WarCry));
	CooldownTags.AddTag(WarlordTags::Cooldown_WarCry);
}

float UWarlordAbility_WarCry::GetCooldownSeconds() const
{
	return UWarlordCombatSettings::Get().WarCryCooldown;
}

bool UWarlordAbility_WarCry::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	const AHeroCharacter* Hero = ActorInfo ? Cast<AHeroCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	return Hero && Hero->GetFactionAge() >= UWarlordCombatSettings::Get().WarCryUnlockAge;
}

void UWarlordAbility_WarCry::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	AHeroCharacter* Hero = GetHero();
	if (!Hero || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	Hero->PlayWarCryCosmetic();

	if (HasAuthority(&ActivationInfo))
	{
		TArray<AActor*> Candidates;
		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WarlordWarCry), false);
		Hero->GetWorld()->OverlapMultiByObjectType(Overlaps, Hero->GetActorLocation(), FQuat::Identity,
			FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(UWarlordCombatSettings::Get().WarCryRadius), Params);
		for (const FOverlapResult& Overlap : Overlaps)
		{
			if (AActor* Actor = Overlap.GetActor())
			{
				Candidates.AddUnique(Actor);
			}
		}
		BuffFriendlies(Hero, Candidates);
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

int32 UWarlordAbility_WarCry::BuffFriendlies(AHeroCharacter* Hero, const TArray<AActor*>& Candidates)
{
	if (!Hero || !Hero->HasAuthority())
	{
		return 0;
	}
	const UWarlordCombatSettings& Settings = UWarlordCombatSettings::Get();
	const float RadiusSq = FMath::Square(Settings.WarCryRadius);
	int32 Count = 0;
	for (AActor* Actor : Candidates)
	{
		if (!Actor || !Actor->IsA<APawn>())
		{
			continue;
		}
		const bool bIsHero = Actor == Hero;
		if ((bIsHero && !Settings.bWarCryBuffsHero) || (!bIsHero && !UWarlordCombatLibrary::AreFriendly(Hero, Actor)))
		{
			continue;
		}
		if (FVector::DistSquared(Actor->GetActorLocation(), Hero->GetActorLocation()) > RadiusSq)
		{
			continue;
		}
		if (UWarCryBuffComponent::ApplyTo(Actor, Settings.WarCryDamageMultiplier, Settings.WarCryDuration))
		{
			++Count;
		}
	}
	return Count;
}
