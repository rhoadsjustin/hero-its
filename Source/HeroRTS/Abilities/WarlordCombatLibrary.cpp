#include "Abilities/WarlordCombatLibrary.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Abilities/WarCryBuffComponent.h"
#include "Abilities/WarlordEffects.h"
#include "Abilities/WarlordGameplayTags.h"
#include "Abilities/WarlordStunComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Abilities/WarlordCombatSettings.h"
#include "Game/HeroRTSPlayerState.h"
#include "Gear/HeroGear.h"
#include "Hero/HeroCharacter.h"
#include "GameFramework/Pawn.h"
#include "GenericTeamAgentInterface.h"

namespace
{
	const AHeroRTSPlayerState* FindPlayerState(const AActor* Actor)
	{
		// Walk up owner/instigator links: a unit's owner or instigator is its player's pawn or controller.
		for (int32 Depth = 0; Actor && Depth < 4; ++Depth)
		{
			if (const AHeroRTSPlayerState* PS = Cast<AHeroRTSPlayerState>(Actor))
			{
				return PS;
			}
			if (const APawn* Pawn = Cast<APawn>(Actor))
			{
				if (const AHeroRTSPlayerState* PS = Pawn->GetPlayerState<AHeroRTSPlayerState>())
				{
					return PS;
				}
			}
			if (const AController* Controller = Cast<AController>(Actor))
			{
				if (const AHeroRTSPlayerState* PS = Controller->GetPlayerState<AHeroRTSPlayerState>())
				{
					return PS;
				}
			}
			const AActor* Next = Actor->GetOwner();
			Actor = Next ? Next : Actor->GetInstigator();
		}
		return nullptr;
	}
}

uint8 UWarlordCombatLibrary::GetTeamId(const AActor* Actor)
{
	if (!Actor)
	{
		return NoTeam;
	}
	if (const IGenericTeamAgentInterface* TeamAgent = Cast<const IGenericTeamAgentInterface>(Actor))
	{
		const FGenericTeamId Team = TeamAgent->GetGenericTeamId();
		if (Team != FGenericTeamId::NoTeam)
		{
			return Team.GetId();
		}
	}
	if (const AHeroRTSPlayerState* PS = FindPlayerState(Actor))
	{
		return PS->GetTeamId();
	}
	return NoTeam;
}

bool UWarlordCombatLibrary::AreFriendly(const AActor* A, const AActor* B)
{
	const uint8 TeamA = GetTeamId(A);
	return TeamA != NoTeam && TeamA == GetTeamId(B);
}

bool UWarlordCombatLibrary::CanHit(const AActor* Attacker, const AActor* Target)
{
	return Target && Target != Attacker && IsValid(Target) && Target->CanBeDamaged() && !AreFriendly(Attacker, Target);
}

bool UWarlordCombatLibrary::IsInFrontArc(const AActor* Self, const FVector& OtherLocation, float ArcDegrees)
{
	if (!Self)
	{
		return false;
	}
	FVector ToOther = OtherLocation - Self->GetActorLocation();
	ToOther.Z = 0.f;
	if (ToOther.IsNearlyZero())
	{
		return true;
	}
	FVector Forward = Self->GetActorForwardVector();
	Forward.Z = 0.f;
	const float CosHalf = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(ArcDegrees, 0.f, 360.f) * 0.5f));
	return FVector::DotProduct(Forward.GetSafeNormal(), ToOther.GetSafeNormal()) >= CosHalf - KINDA_SMALL_NUMBER;
}

TArray<AActor*> UWarlordCombatLibrary::FilterTargetsInArc(const AActor* Attacker, const TArray<AActor*>& Candidates,
	const FVector& Origin, const FVector& Forward, float Range, float ArcDegrees, int32 MaxTargets)
{
	const FVector Flat = FVector(Forward.X, Forward.Y, 0.f).GetSafeNormal();
	const float CosHalf = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(ArcDegrees, 0.f, 360.f) * 0.5f));

	TArray<TPair<float, AActor*>> InRange;
	for (AActor* Candidate : Candidates)
	{
		if (!CanHit(Attacker, Candidate))
		{
			continue;
		}
		FVector ToTarget = Candidate->GetActorLocation() - Origin;
		ToTarget.Z = 0.f;
		// Measure to the target's edge, not its centre, so big targets (buildings) are reachable.
		const float Radius = Candidate->GetSimpleCollisionRadius();
		const float Distance = FMath::Max(0.f, ToTarget.Size() - Radius);
		if (Distance > Range)
		{
			continue;
		}
		if (!ToTarget.IsNearlyZero() && ToTarget.Size() > Radius
			&& FVector::DotProduct(Flat, ToTarget.GetSafeNormal()) < CosHalf - KINDA_SMALL_NUMBER)
		{
			continue;
		}
		InRange.AddUnique(TPair<float, AActor*>(Distance, Candidate));
	}

	InRange.Sort([](const TPair<float, AActor*>& A, const TPair<float, AActor*>& B) { return A.Key < B.Key; });

	TArray<AActor*> Result;
	for (const TPair<float, AActor*>& Entry : InRange)
	{
		if (Result.Num() >= MaxTargets)
		{
			break;
		}
		Result.AddUnique(Entry.Value);
	}
	return Result;
}

TArray<AActor*> UWarlordCombatLibrary::FindTargetsInArc(const AActor* Attacker, float Range, float ArcDegrees, int32 MaxTargets)
{
	TArray<AActor*> Candidates;
	UWorld* World = Attacker ? Attacker->GetWorld() : nullptr;
	if (!World)
	{
		return Candidates;
	}

	// Generous sphere so large targets whose centre is out of reach still overlap.
	const float QueryRadius = Range + 500.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WarlordSwing), false, Attacker);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_Destructible);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);

	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Attacker->GetActorLocation(), FQuat::Identity, Objects,
		FCollisionShape::MakeSphere(QueryRadius), Params);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		if (AActor* Actor = Overlap.GetActor())
		{
			Candidates.AddUnique(Actor);
		}
	}

	return FilterTargetsInArc(Attacker, Candidates, Attacker->GetActorLocation(), Attacker->GetActorForwardVector(),
		Range, ArcDegrees, MaxTargets);
}

void UWarlordCombatLibrary::ApplyStun(AActor* Instigator, AActor* Target, float Seconds)
{
	if (!Target || !Target->HasAuthority() || Seconds <= 0.f)
	{
		return;
	}

	if (UAbilitySystemComponent* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target))
	{
		FGameplayEffectContextHandle Context = TargetASC->MakeEffectContext();
		Context.AddInstigator(Instigator, Instigator);
		FGameplayEffectSpecHandle Spec = TargetASC->MakeOutgoingSpec(UWarlordStunEffect::StaticClass(), 1.f, Context);
		if (Spec.IsValid())
		{
			Spec.Data->SetSetByCallerMagnitude(WarlordTags::SetByCaller_Duration, Seconds);
			TargetASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
		}
		return;
	}

	UWarlordStunComponent::ApplyTo(Target, Seconds);
}

bool UWarlordCombatLibrary::IsStunned(const AActor* Target)
{
	if (!Target)
	{
		return false;
	}
	if (const UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<AActor*>(Target)))
	{
		if (ASC->HasMatchingGameplayTag(WarlordTags::State_Stunned))
		{
			return true;
		}
	}
	const UWarlordStunComponent* Stun = Target->FindComponentByClass<UWarlordStunComponent>();
	return Stun && Stun->IsStunned();
}

float UWarlordCombatLibrary::GetOutgoingDamageMultiplier(const AActor* Attacker)
{
	const UWarCryBuffComponent* Buff = Attacker ? Attacker->FindComponentByClass<UWarCryBuffComponent>() : nullptr;
	return (Buff ? Buff->GetMultiplier() : 1.f) * HeroGear::GetDamageMultiplier(Attacker);
}

float UWarlordCombatLibrary::GetBuildingDamageMultiplier(const AActor* DamageCauser)
{
	const AHeroCharacter* Hero = Cast<AHeroCharacter>(DamageCauser);
	return Hero ? FMath::Max(0.f, Hero->GetCurrentWeaponStats().BuildingDamageMultiplier) : 1.f;
}
