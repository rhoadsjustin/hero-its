#include "Buildings/HeroTownHall.h"

#include "Economy/ResourceDropOffComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Game/HeroRTSGameMode.h"

FOnHeroBuildingEvent AHeroTownHall::OnAnyTownHallReady;

AHeroTownHall::AHeroTownHall()
{
	// Code fallbacks; the tuned numbers live in Config/DefaultGame.ini.
	MaxHealth = 3000.f;
	Cost = FResourceAmount(400, 300);
	FootprintExtent = FVector(500.f, 500.f, 350.f);

	DropOff = CreateDefaultSubobject<UResourceDropOffComponent>(TEXT("DropOff"));
}

AHeroTownHall* AHeroTownHall::FindTownHallForTeam(const UWorld* World, uint8 InTeamId)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AHeroTownHall> It(const_cast<UWorld*>(World)); It; ++It)
	{
		if (IsValid(*It) && !It->IsDestroyed() && It->GetTeamId() == InTeamId)
		{
			return *It;
		}
	}
	return nullptr;
}

FVector AHeroTownHall::GetDropOffLocation() const
{
	// GUESS: the front face (local +X), just outside the walls, at ground level.
	const FVector Front = GetActorForwardVector() * (FootprintExtent.X + 100.f);
	return GetActorLocation() + Front - FVector(0.f, 0.f, FootprintExtent.Z);
}

void AHeroTownHall::BeginPlay()
{
	Super::BeginPlay();

	// The team is set by placement (or in the level) before BeginPlay.
	DropOff->SetTeamId(GetTeamId());

	// GUESS: buildings finish instantly in milestone 1, so "placed" means "finished".
	if (HasAuthority() && !IsDestroyed())
	{
		OnAnyTownHallReady.Broadcast(this);
		// The hero respawns here while it stands.
		if (AHeroRTSGameMode* GameMode = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
		{
			GameMode->RegisterTownHall(this, GetTeamId());
		}
	}
}

void AHeroTownHall::HandleDestroyedOnServer()
{
	Super::HandleDestroyedOnServer();
	// A razed town hall takes no more deliveries; workers look for another or wait.
	DropOff->SetAcceptsDeliveries(false);
}
