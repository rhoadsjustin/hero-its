#include "Progression/HeroProgressionComponent.h"

#include "Game/HeroRTSPlayerState.h"
#include "HeroRTS.h"
#include "Net/UnrealNetwork.h"
#include "Progression/HeroRTSProgressionSettings.h"

UHeroProgressionComponent::UHeroProgressionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UHeroProgressionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UHeroProgressionComponent, XP);
}

UHeroProgressionComponent* UHeroProgressionComponent::Find(const AActor* PlayerState)
{
	return PlayerState ? PlayerState->FindComponentByClass<UHeroProgressionComponent>() : nullptr;
}

UHeroProgressionComponent* UHeroProgressionComponent::FindOrAdd(AHeroRTSPlayerState* PlayerState)
{
	if (!PlayerState)
	{
		return nullptr;
	}
	if (UHeroProgressionComponent* Existing = Find(PlayerState))
	{
		return Existing;
	}
	if (!PlayerState->HasAuthority())
	{
		return nullptr;
	}
	// A stable name lets clients match the replicated subobject.
	UHeroProgressionComponent* Added = NewObject<UHeroProgressionComponent>(PlayerState, TEXT("HeroProgression"));
	PlayerState->AddInstanceComponent(Added);
	Added->RegisterComponent();
	return Added;
}

AHeroRTSPlayerState* UHeroProgressionComponent::GetHeroPlayerState() const
{
	return Cast<AHeroRTSPlayerState>(GetOwner());
}

bool UHeroProgressionComponent::HasAuthority() const
{
	return GetOwner() && GetOwner()->HasAuthority();
}

int32 UHeroProgressionComponent::GetXPForNextLevel() const
{
	const TArray<int32>& Thresholds = GetDefault<UHeroRTSProgressionSettings>()->TotalXPForLevel;
	const int32 Level = UHeroRTSProgressionSettings::LevelForXP(XP, Thresholds);
	return Thresholds.IsValidIndex(Level - 1) ? Thresholds[Level - 1] : INDEX_NONE;
}

void UHeroProgressionComponent::AddXP(int32 Amount)
{
	if (!HasAuthority() || Amount <= 0)
	{
		return;
	}
	XP += Amount;
	GetOwner()->ForceNetUpdate();
	OnXPChanged.Broadcast(this);

	if (AHeroRTSPlayerState* PS = GetHeroPlayerState())
	{
		const int32 NewLevel = UHeroRTSProgressionSettings::LevelForXP(XP, GetDefault<UHeroRTSProgressionSettings>()->TotalXPForLevel);
		if (NewLevel > PS->GetHeroLevel())
		{
			UE_LOG(LogHeroRTS, Log, TEXT("%s reached hero level %d (%d XP)"), *PS->GetPlayerName(), NewLevel, XP);
			PS->SetHeroLevel(NewLevel);
		}
	}
}

FResourceAmount UHeroProgressionComponent::GetNextAgeCost() const
{
	const AHeroRTSPlayerState* PS = GetHeroPlayerState();
	if (PS && PS->GetFactionAge() < GetDefault<UHeroRTSProgressionSettings>()->MaxFactionAge)
	{
		return GetDefault<UHeroRTSProgressionSettings>()->GetCostToAdvanceFrom(PS->GetFactionAge());
	}
	return FResourceAmount();
}

bool UHeroProgressionComponent::CanAdvanceAge() const
{
	const AHeroRTSPlayerState* PS = GetHeroPlayerState();
	if (!PS || PS->GetFactionAge() >= GetDefault<UHeroRTSProgressionSettings>()->MaxFactionAge)
	{
		return false;
	}
	return PS->CanAfford(GetNextAgeCost());
}

bool UHeroProgressionComponent::TryAdvanceAge()
{
	AHeroRTSPlayerState* PS = GetHeroPlayerState();
	if (!HasAuthority() || !PS || !CanAdvanceAge())
	{
		return false;
	}
	// GUESS: the age arrives at once. Age of Empires style research time can come later.
	if (!PS->TrySpend(GetNextAgeCost()))
	{
		return false;
	}
	const EFactionAge Next = static_cast<EFactionAge>(static_cast<uint8>(PS->GetFactionAge()) + 1);
	PS->SetFactionAge(Next);
	UE_LOG(LogHeroRTS, Log, TEXT("%s advanced to Age %d"), *PS->GetPlayerName(), static_cast<int32>(Next) + 1);
	return true;
}

void UHeroProgressionComponent::ServerRequestAdvanceAge_Implementation()
{
	TryAdvanceAge();
}
