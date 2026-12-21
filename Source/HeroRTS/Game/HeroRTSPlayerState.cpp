#include "Game/HeroRTSPlayerState.h"

#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "Player/HeroPlayerController.h"

AHeroRTSPlayerState::AHeroRTSPlayerState()
{
	// View mode toggles should feel instant for remote clients too.
	SetNetUpdateFrequency(30.f);
}

void AHeroRTSPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AHeroRTSPlayerState, ViewMode);
	DOREPLIFETIME(AHeroRTSPlayerState, Resources);
	DOREPLIFETIME(AHeroRTSPlayerState, FactionAge);
	DOREPLIFETIME(AHeroRTSPlayerState, HeroLevel);
	DOREPLIFETIME(AHeroRTSPlayerState, TeamId);
	DOREPLIFETIME(AHeroRTSPlayerState, MatchStats);
	DOREPLIFETIME(AHeroRTSPlayerState, RespawnServerTime);
	DOREPLIFETIME(AHeroRTSPlayerState, GearMask);
}

void AHeroRTSPlayerState::SetViewMode(EHeroViewMode NewMode)
{
	if (!HasAuthority() || ViewMode == NewMode)
	{
		return;
	}

	ViewMode = NewMode;
	ForceNetUpdate();

	// OnRep does not run on the server, so the listen-server host is told directly.
	NotifyOwningController();
}

void AHeroRTSPlayerState::OnRep_ViewMode()
{
	NotifyOwningController();
}

void AHeroRTSPlayerState::NotifyOwningController()
{
	if (AHeroPlayerController* PC = Cast<AHeroPlayerController>(GetPlayerController()))
	{
		if (PC->IsLocalController())
		{
			PC->ApplyViewMode(ViewMode);
		}
	}
}

void AHeroRTSPlayerState::AddResources(const FResourceAmount& Amount)
{
	if (!HasAuthority())
	{
		return;
	}
	Resources.Wood += FMath::Max(0, Amount.Wood);
	Resources.Stone += FMath::Max(0, Amount.Stone);
	ForceNetUpdate();
	OnResourcesChanged.Broadcast(this);
}

bool AHeroRTSPlayerState::TrySpend(const FResourceAmount& Cost)
{
	if (!HasAuthority() || Cost.Wood < 0 || Cost.Stone < 0 || !CanAfford(Cost))
	{
		return false;
	}
	Resources.Wood -= Cost.Wood;
	Resources.Stone -= Cost.Stone;
	ForceNetUpdate();
	OnResourcesChanged.Broadcast(this);
	return true;
}

void AHeroRTSPlayerState::SetFactionAge(EFactionAge NewAge)
{
	if (!HasAuthority() || FactionAge == NewAge)
	{
		return;
	}
	FactionAge = NewAge;
	ForceNetUpdate();
	OnFactionAgeChanged.Broadcast(this);
}

void AHeroRTSPlayerState::SetHeroLevel(int32 NewLevel)
{
	NewLevel = FMath::Max(1, NewLevel);
	if (!HasAuthority() || HeroLevel == NewLevel)
	{
		return;
	}
	HeroLevel = NewLevel;
	ForceNetUpdate();
	OnHeroLevelChanged.Broadcast(this);
}

void AHeroRTSPlayerState::SetTeamId(uint8 NewTeamId)
{
	if (HasAuthority())
	{
		TeamId = NewTeamId;
	}
}

void AHeroRTSPlayerState::RecordKill(bool bBuilding)
{
	if (HasAuthority())
	{
		++MatchStats.Kills;
		MatchStats.BuildingsRazed += bBuilding ? 1 : 0;
	}
}

void AHeroRTSPlayerState::RecordHeroDeath()
{
	if (HasAuthority())
	{
		++MatchStats.HeroDeaths;
	}
}

void AHeroRTSPlayerState::RecordUnitTrained()
{
	if (HasAuthority())
	{
		++MatchStats.UnitsTrained;
	}
}

void AHeroRTSPlayerState::RecordUnitLost()
{
	if (HasAuthority())
	{
		++MatchStats.UnitsLost;
	}
}

void AHeroRTSPlayerState::RecordGathered(const FResourceAmount& Amount)
{
	if (HasAuthority())
	{
		MatchStats.Gathered.Wood += FMath::Max(0, Amount.Wood);
		MatchStats.Gathered.Stone += FMath::Max(0, Amount.Stone);
	}
}

TArray<EHeroGear> AHeroRTSPlayerState::GetGear() const
{
	TArray<EHeroGear> Held;
	for (int32 i = 0; i < HeroGear::Num; ++i)
	{
		if (HasGear(static_cast<EHeroGear>(i)))
		{
			Held.Add(static_cast<EHeroGear>(i));
		}
	}
	return Held;
}

bool AHeroRTSPlayerState::GrantGear(EHeroGear Gear)
{
	if (!HasAuthority() || Gear >= EHeroGear::Count || HasGear(Gear))
	{
		return false;
	}
	GearMask |= GearBit(Gear);
	ForceNetUpdate();
	NotifyGearAdded(Gear);
	return true;
}

void AHeroRTSPlayerState::OnRep_GearMask(uint8 OldMask)
{
	for (const EHeroGear Gear : GetGear())
	{
		if (!(OldMask & GearBit(Gear)))
		{
			NotifyGearAdded(Gear);
		}
	}
}

void AHeroRTSPlayerState::NotifyGearAdded(EHeroGear Gear)
{
	LastGear = Gear;
	LastGearTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	OnGearChanged.Broadcast(this, Gear);
}

void AHeroRTSPlayerState::SetRespawnTime(float ServerTime)
{
	if (HasAuthority())
	{
		RespawnServerTime = ServerTime;
	}
}

float AHeroRTSPlayerState::GetRespawnSecondsLeft() const
{
	if (RespawnServerTime <= -2.f)
	{
		return -1.f;
	}
	if (RespawnServerTime < 0.f)
	{
		return 0.f;
	}
	const UWorld* World = GetWorld();
	const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
	const float Now = GS ? GS->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.f);
	return FMath::Max(0.f, RespawnServerTime - Now);
}
