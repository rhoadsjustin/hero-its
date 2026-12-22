#include "Feedback/HeroFeedbackSubsystem.h"

#include "AbilitySystemComponent.h"
#include "Abilities/WarlordGameplayTags.h"
#include "Art/HeroCharacterArtComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Feedback/HeroBurst.h"
#include "Feedback/HeroVitals.h"
#include "Game/HeroRTSGameState.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Gear/HeroGear.h"
#include "Hero/HeroCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Units/UnitTeams.h"

namespace
{
	constexpr int32 MaxBursts = 24;
	constexpr int32 MaxDamageNumbers = 40;
	constexpr double HurtSeconds = 0.45;
	/** An enemy this close to one of the player's buildings raises the alarm, in cm. */
	constexpr float AttackAlertDistance = 2200.f;
	constexpr double AttackAlertCooldown = 30.0;
	/** The same sound is not started twice within this many seconds, so a brawl stays readable. */
	constexpr double SoundGap = 0.06;

	const FLinearColor ChunkDust(0.45f, 0.38f, 0.28f);
	const FLinearColor ChunkWood(0.32f, 0.18f, 0.08f);
	const FLinearColor ChunkGold(1.f, 0.72f, 0.2f);
	const FLinearColor ChunkSteel(0.75f, 0.8f, 0.85f);
}

// ---------------------------------------------------------------------------------------------
// Setup and lookups
// ---------------------------------------------------------------------------------------------

bool UHeroFeedbackSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer && Super::ShouldCreateSubsystem(Outer);
}

TStatId UHeroFeedbackSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UHeroFeedbackSubsystem, STATGROUP_Tickables);
}

UHeroFeedbackSubsystem* UHeroFeedbackSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UHeroFeedbackSubsystem>() : nullptr;
}

APlayerController* UHeroFeedbackSubsystem::GetLocalPlayer() const
{
	const UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	return PC && PC->IsLocalController() ? PC : nullptr;
}

uint8 UHeroFeedbackSubsystem::GetLocalTeam() const
{
	const APlayerController* PC = GetLocalPlayer();
	const AHeroRTSPlayerState* PS = PC ? PC->GetPlayerState<AHeroRTSPlayerState>() : nullptr;
	return PS ? PS->GetTeamId() : 255;
}

AHeroBurst* UHeroFeedbackSubsystem::GetBurst()
{
	Bursts.RemoveAll([](const AHeroBurst* Burst) { return !IsValid(Burst); });
	for (AHeroBurst* Burst : Bursts)
	{
		if (!Burst->IsPlaying())
		{
			return Burst;
		}
	}
	if (Bursts.Num() < MaxBursts)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AHeroBurst* Burst = GetWorld()->SpawnActor<AHeroBurst>(Params))
		{
			Bursts.Add(Burst);
			return Burst;
		}
		return nullptr;
	}
	// All busy: take the oldest one over.
	AHeroBurst* Oldest = Bursts[0];
	Bursts.RemoveAt(0);
	Bursts.Add(Oldest);
	return Oldest;
}

// ---------------------------------------------------------------------------------------------
// Sound
// ---------------------------------------------------------------------------------------------

FString UHeroFeedbackSubsystem::GetSoundName(EHeroSound Sound)
{
	return TEXT("S_") + StaticEnum<EHeroSound>()->GetNameStringByValue(static_cast<int64>(Sound));
}

USoundBase* UHeroFeedbackSubsystem::GetSound(EHeroSound Sound)
{
	if (const TObjectPtr<USoundBase>* Known = Sounds.Find(Sound))
	{
		return *Known;
	}
	const FString Name = GetSoundName(Sound);
	USoundBase* Asset = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	Sounds.Add(Sound, Asset); // remembers a missing one too
	return Asset;
}

void UHeroFeedbackSubsystem::PlayAt(EHeroSound Sound, const FVector& Location, float Volume)
{
	const double Now = GetWorld()->GetTimeSeconds();
	double& Last = LastPlayed.FindOrAdd(Sound, -1000.0);
	USoundBase* Asset = Now - Last >= SoundGap ? GetSound(Sound) : nullptr;
	if (!Asset)
	{
		return;
	}
	Last = Now;
	if (!Attenuation)
	{
		// Wide enough to hear a fight from the command camera, which sits 20 to 50 m up.
		Attenuation = NewObject<USoundAttenuation>(this);
		Attenuation->Attenuation.AttenuationShapeExtents = FVector(1200.f);
		Attenuation->Attenuation.FalloffDistance = 6000.f;
	}
	UGameplayStatics::PlaySoundAtLocation(this, Asset, Location, Volume, FMath::FRandRange(0.93f, 1.07f), 0.f, Attenuation);
}

void UHeroFeedbackSubsystem::PlayUISound(EHeroSound Sound)
{
	if (USoundBase* Asset = GetSound(Sound))
	{
		UGameplayStatics::PlaySound2D(this, Asset, 1.f, 1.f, 0.f, nullptr, nullptr, /*bIsUISound*/ true);
	}
}

// ---------------------------------------------------------------------------------------------
// Reported moments
// ---------------------------------------------------------------------------------------------

void UHeroFeedbackSubsystem::SwingAt(const AActor* Hero)
{
	if (UHeroFeedbackSubsystem* Self = Get(Hero))
	{
		Self->PlayAt(EHeroSound::Swing, Hero->GetActorLocation(), 0.7f);
	}
}

void UHeroFeedbackSubsystem::ShieldBashAt(const AActor* Hero)
{
	if (UHeroFeedbackSubsystem* Self = Get(Hero))
	{
		Self->PlayAt(EHeroSound::ShieldBash, Hero->GetActorLocation());
		if (AHeroBurst* Burst = Self->GetBurst())
		{
			Burst->PlaySpray(Hero->GetActorLocation() + Hero->GetActorForwardVector() * 110.f, ChunkSteel, 8, 10.f, 380.f, 0.35f);
		}
	}
}

void UHeroFeedbackSubsystem::WarCryAt(const AActor* Hero, float Radius)
{
	if (UHeroFeedbackSubsystem* Self = Get(Hero))
	{
		Self->PlayAt(EHeroSound::WarCry, Hero->GetActorLocation());
		if (AHeroBurst* Burst = Self->GetBurst())
		{
			Burst->PlayRing(Hero->GetActorLocation() - FVector(0.f, 0.f, 75.f), ChunkGold, AHeroBurst::MaxChunks, 34.f, Radius, 0.8f);
		}
	}
}

void UHeroFeedbackSubsystem::TowerShot(const UObject* WorldContext, const FVector& From, const FVector& To)
{
	if (UHeroFeedbackSubsystem* Self = Get(WorldContext))
	{
		Self->PlayAt(EHeroSound::Arrow, From, 0.7f);
		if (AHeroBurst* Burst = Self->GetBurst())
		{
			Burst->PlayBolt(From, To, ChunkWood, 0.18f);
		}
	}
}

void UHeroFeedbackSubsystem::OrderMarker(const UObject* WorldContext, const FVector& Location, bool bAttack)
{
	if (UHeroFeedbackSubsystem* Self = Get(WorldContext))
	{
		Self->PlayUISound(EHeroSound::Order);
		if (AHeroBurst* Burst = Self->GetBurst())
		{
			Burst->PlayRing(Location + FVector(0.f, 0.f, 12.f), bAttack ? FLinearColor(0.9f, 0.08f, 0.04f) : FLinearColor(0.1f, 0.8f, 0.2f),
				10, 20.f, 90.f, 0.5f);
		}
	}
}

void UHeroFeedbackSubsystem::Notice(const UObject* WorldContext, const FString& Text)
{
	if (UHeroFeedbackSubsystem* Self = Get(WorldContext))
	{
		Self->SetMessage(Text, false, 2.5);
		Self->PlayUISound(EHeroSound::Refused);
	}
}

// ---------------------------------------------------------------------------------------------
// Watching the match
// ---------------------------------------------------------------------------------------------

void UHeroFeedbackSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!World || !World->HasBegunPlay() || World->IsPaused())
	{
		return;
	}
	++Frame;
	FHeroVitals::ForEach(World, [this](AActor* Actor, const FHeroVitals& Vitals) { Observe(Actor, Vitals); });
	for (auto It = Tracked.CreateIterator(); It; ++It)
	{
		if (It->Value.SeenFrame != Frame)
		{
			It.RemoveCurrent();
		}
	}

	const double Now = World->GetTimeSeconds();
	DamageNumbers.RemoveAll([Now](const FHeroDamageNumber& Number) { return Now - Number.Time > DamageNumberSeconds; });

	WatchPlayer();
	WatchForAttackers();

	if (!Ambience)
	{
		if (USoundBase* Wind = GetSound(EHeroSound::Wind))
		{
			Ambience = UGameplayStatics::SpawnSound2D(this, Wind, 0.35f);
		}
	}
}

void UHeroFeedbackSubsystem::Observe(AActor* Actor, const FHeroVitals& Vitals)
{
	FTracked* Known = Tracked.Find(Actor);
	if (!Known)
	{
		FTracked Fresh;
		Fresh.Health = Vitals.Health;
		Fresh.bDead = Vitals.bDead;
		Fresh.SeenFrame = Frame;
		Tracked.Add(Actor, Fresh);
		// New arrivals on the player's side, but not whatever is there when the match opens.
		if (GetWorld()->GetTimeSeconds() > 1.0 && Vitals.TeamId == GetLocalTeam() && !Vitals.bDead && !Vitals.bHero)
		{
			PlayAt(Vitals.bBuilding ? EHeroSound::BuildingPlaced : EHeroSound::UnitReady, Actor->GetActorLocation());
			if (AHeroBurst* Burst = Vitals.bBuilding ? GetBurst() : nullptr)
			{
				const FVector Extent = Actor->GetComponentsBoundingBox().GetExtent();
				Burst->PlayRing(Actor->GetActorLocation() - FVector(0.f, 0.f, Vitals.HalfHeight - 30.f), ChunkDust, AHeroBurst::MaxChunks, 60.f,
					Extent.Size2D() * 1.1f, 0.7f);
			}
		}
		return;
	}

	Known->SeenFrame = Frame;
	const float Lost = Known->Health - Vitals.Health;
	const bool bDied = Vitals.bDead && !Known->bDead;
	Known->Health = Vitals.Health;
	Known->bDead = Vitals.bDead;
	if (Lost > 0.5f)
	{
		Known->LastHitTime = GetWorld()->GetTimeSeconds();
		HandleHit(Actor, Vitals, Lost);
	}
	if (bDied)
	{
		HandleDeath(Actor, Vitals);
	}
}

void UHeroFeedbackSubsystem::HandleHit(AActor* Actor, const FHeroVitals& Vitals, float Amount)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector At = Actor->GetActorLocation() + FVector(0.f, 0.f, Vitals.bBuilding ? -Vitals.HalfHeight * 0.4f : 30.f);
	const bool bMine = Vitals.TeamId == GetLocalTeam();

	const AHeroCharacter* Hero = Cast<AHeroCharacter>(Actor);
	const UAbilitySystemComponent* Abilities = Hero ? Hero->GetAbilitySystemComponent() : nullptr;
	const bool bBlocked = Abilities && Abilities->HasMatchingGameplayTag(WarlordTags::State_Blocking);

	PlayAt(bBlocked ? EHeroSound::Blocked : (Vitals.bBuilding || Vitals.bDummy) ? EHeroSound::HitBuilding : EHeroSound::HitFlesh, At);
	if (AHeroBurst* Burst = GetBurst())
	{
		const FLinearColor Color = bBlocked ? ChunkSteel : (Vitals.bBuilding || Vitals.bDummy) ? ChunkWood
			: UHeroCharacterArtComponent::TeamColor(Vitals.TeamId);
		// Hits on a wall are felt at its near side; the centre would hide the chunks inside.
		FVector From = At;
		if (Vitals.bBuilding)
		{
			if (const APlayerController* PC = GetLocalPlayer(); PC && PC->GetPawn())
			{
				const FVector Toward = (PC->GetPawn()->GetActorLocation() - At).GetSafeNormal2D();
				From = At + Toward * Actor->GetSimpleCollisionRadius() * 0.8f;
			}
		}
		Burst->PlaySpray(From, Color, 7, Vitals.bBuilding ? 18.f : 11.f, 330.f, 0.4f);
	}

	FHeroDamageNumber Number;
	Number.Location = Actor->GetActorLocation() + FVector(FMath::FRandRange(-25.f, 25.f), FMath::FRandRange(-25.f, 25.f), Vitals.bBuilding ? 60.f : Vitals.HalfHeight);
	Number.Amount = Amount;
	Number.Time = Now;
	Number.bMine = bMine;
	if (DamageNumbers.Num() >= MaxDamageNumbers)
	{
		DamageNumbers.RemoveAt(0);
	}
	DamageNumbers.Add(Number);

	APlayerController* PC = GetLocalPlayer();
	if (PC && Hero && PC->GetPawn() == Hero)
	{
		LastHurtTime = Now;
		PC->PlayDynamicForceFeedback(bBlocked ? 0.25f : 0.6f, 0.15f, true, true, true, true);
	}
	if (bMine && Vitals.bBuilding && Now >= NextAttackAlertTime)
	{
		NextAttackAlertTime = Now + AttackAlertCooldown;
		SetMessage(TEXT("Your base is under attack!"), true, 4.0);
		PlayUISound(EHeroSound::Alarm);
	}
}

void UHeroFeedbackSubsystem::HandleDeath(AActor* Actor, const FHeroVitals& Vitals)
{
	const FVector At = Actor->GetActorLocation();
	if (Vitals.bBuilding)
	{
		PlayAt(EHeroSound::BuildingFalls, At);
		if (AHeroBurst* Burst = GetBurst())
		{
			Burst->PlaySpray(At, ChunkWood, AHeroBurst::MaxChunks, 90.f, 900.f, 1.6f);
		}
		if (AHeroBurst* Burst = GetBurst())
		{
			Burst->PlayRing(At - FVector(0.f, 0.f, Vitals.HalfHeight - 40.f), ChunkDust, AHeroBurst::MaxChunks, 120.f, 1100.f, 1.2f);
		}
		return;
	}
	PlayAt(Vitals.bHero ? EHeroSound::HeroDeath : EHeroSound::UnitDeath, At);
	if (AHeroBurst* Burst = GetBurst())
	{
		Burst->PlaySpray(At, Vitals.bDummy ? ChunkWood : UHeroCharacterArtComponent::TeamColor(Vitals.TeamId), 14, 16.f, 420.f, 0.7f);
	}
}

void UHeroFeedbackSubsystem::WatchPlayer()
{
	const APlayerController* PC = GetLocalPlayer();
	const AHeroRTSPlayerState* PS = PC ? PC->GetPlayerState<AHeroRTSPlayerState>() : nullptr;
	if (!PS)
	{
		return;
	}
	const APawn* Pawn = PC->GetPawn();
	const int32 Level = PS->GetHeroLevel();
	if (SeenLevel >= 0 && Level > SeenLevel)
	{
		SetMessage(FString::Printf(TEXT("Hero level %d: your army can grow larger"), Level), false, 3.5);
		PlayUISound(EHeroSound::LevelUp);
		if (AHeroBurst* Burst = Pawn ? GetBurst() : nullptr)
		{
			Burst->PlaySpray(Pawn->GetActorLocation(), ChunkGold, 18, 14.f, 520.f, 0.9f);
		}
	}
	SeenLevel = Level;

	const int32 Age = static_cast<int32>(PS->GetFactionAge());
	if (SeenAge >= 0 && Age > SeenAge)
	{
		SetMessage(Age == static_cast<int32>(EFactionAge::Age2) ? TEXT("Age 2: war axe and War Cry unlocked")
			: TEXT("Age 3: the warhammer breaks buildings"), false, 4.0);
		PlayUISound(EHeroSound::AgeUp);
		if (AHeroBurst* Burst = Pawn ? GetBurst() : nullptr)
		{
			Burst->PlayRing(Pawn->GetActorLocation() - FVector(0.f, 0.f, 75.f), ChunkGold, AHeroBurst::MaxChunks, 30.f, 600.f, 0.9f);
		}
	}
	SeenAge = Age;

	const int32 Gear = PS->GetGear().Num();
	if (SeenGear >= 0 && Gear > SeenGear)
	{
		SetMessage(FString::Printf(TEXT("%s: %s"), *HeroGear::GetName(PS->GetLastGear()).ToString(),
			*HeroGear::GetDescription(PS->GetLastGear()).ToString()), false, 6.0);
		PlayUISound(EHeroSound::GearPickup);
	}
	SeenGear = Gear;

	const AHeroRTSGameState* GS = GetWorld()->GetGameState<AHeroRTSGameState>();
	const int32 Winner = GS ? GS->GetWinningTeam() : INDEX_NONE;
	if (Winner != SeenWinner && Winner != INDEX_NONE)
	{
		PlayUISound(Winner == PS->GetTeamId() ? EHeroSound::Victory : EHeroSound::Defeat);
	}
	SeenWinner = Winner;
}

void UHeroFeedbackSubsystem::WatchForAttackers()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextAttackerScanTime || Now < NextAttackAlertTime)
	{
		return;
	}
	NextAttackerScanTime = Now + 0.5;

	const uint8 MyTeam = GetLocalTeam();
	TArray<FVector> Mine;
	TArray<FVector> Theirs;
	FHeroVitals::ForEach(GetWorld(), [&](AActor* Actor, const FHeroVitals& Vitals)
	{
		if (Vitals.bDead || Vitals.bDummy)
		{
			return;
		}
		if (Vitals.TeamId == MyTeam && Vitals.bBuilding)
		{
			Mine.Add(Actor->GetActorLocation());
		}
		// Units on the march. Defenders at their own hall don't count, however close the bases are,
		// and neither do the neutral guards around a gear chest.
		else if (Vitals.TeamId != MyTeam && Vitals.TeamId != HeroRTSTeams::Neutral && !Vitals.bBuilding && !Vitals.bHero && Actor->GetVelocity().Size2D() > 50.f)
		{
			Theirs.Add(Actor->GetActorLocation());
		}
	});
	for (const FVector& Building : Mine)
	{
		for (const FVector& Enemy : Theirs)
		{
			if (FVector::Dist2D(Building, Enemy) < AttackAlertDistance)
			{
				NextAttackAlertTime = Now + AttackAlertCooldown;
				SetMessage(TEXT("Enemies are closing in on your base"), true, 4.0);
				PlayUISound(EHeroSound::Alarm);
				return;
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// For the HUD
// ---------------------------------------------------------------------------------------------

void UHeroFeedbackSubsystem::SetMessage(const FString& Text, bool bUrgent, double Seconds)
{
	const double Now = GetWorld()->GetTimeSeconds();
	// "Can't afford that" must not wipe out "your base is under attack".
	if (bMessageUrgent && !bUrgent && Now < MessageUntil)
	{
		return;
	}
	Message = Text;
	bMessageUrgent = bUrgent;
	MessageUntil = Now + Seconds;
}

FString UHeroFeedbackSubsystem::GetMessage(bool& bOutUrgent) const
{
	bOutUrgent = bMessageUrgent;
	return GetWorld()->GetTimeSeconds() < MessageUntil ? Message : FString();
}

float UHeroFeedbackSubsystem::GetHurtAmount() const
{
	return FMath::Clamp(1.f - static_cast<float>((GetWorld()->GetTimeSeconds() - LastHurtTime) / HurtSeconds), 0.f, 1.f);
}

double UHeroFeedbackSubsystem::GetLastHitTime(const AActor* Actor) const
{
	const FTracked* Known = Tracked.Find(const_cast<AActor*>(Actor));
	return Known ? Known->LastHitTime : -1000.0;
}
