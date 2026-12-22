#include "Gear/GearCache.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/HeroRTSGameMode.h"
#include "Game/HeroRTSPlayerState.h"
#include "Gear/GearGuard.h"
#include "Hero/HeroCharacter.h"
#include "HeroRTS.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Units/ArmySubsystem.h"
#include "Units/UnitTeams.h"

namespace
{
	constexpr float ItemHeight = 150.f;
	constexpr float CheckInterval = 0.2f;

	UStaticMesh* LoadChestMesh(bool bOpen)
	{
		const TCHAR* Path = bOpen ? TEXT("/Game/Art/Gear/SM_GearChestOpen.SM_GearChestOpen") : TEXT("/Game/Art/Gear/SM_GearChest.SM_GearChest");
		return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Path)).LoadSynchronous();
	}

	bool FindGround(const UWorld* World, FVector& InOutAt)
	{
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, InOutAt + FVector(0, 0, 3000), InOutAt - FVector(0, 0, 5000), ECC_WorldStatic))
		{
			return false;
		}
		InOutAt.Z = Hit.ImpactPoint.Z;
		return true;
	}
}

AGearCache::AGearCache()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	// Chests are landmarks: the HUD labels them wherever the command camera is.
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(5.f);

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Chest = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Chest"));
	Chest->SetupAttachment(RootComponent);
	Chest->SetCollisionEnabled(ECollisionEnabled::NoCollision); // heroes walk right up to it
	Chest->SetCanEverAffectNavigation(false);

	Item = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Item"));
	Item->SetupAttachment(RootComponent);
	Item->SetRelativeLocation(FVector(0.f, 0.f, ItemHeight));
	Item->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Item->SetCanEverAffectNavigation(false);
	Item->SetHiddenInGame(true);

	// Placeholder shapes, used only if Content/Art/Gear is missing.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Chest->SetStaticMesh(Cube.Object);
		Chest->SetRelativeScale3D(FVector(0.6f, 0.9f, 0.6f));
		Chest->SetRelativeLocation(FVector(0.f, 0.f, 30.f));
		Item->SetStaticMesh(Cube.Object);
		Item->SetRelativeScale3D(FVector(0.35f));
	}
}

void AGearCache::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGearCache, Gear);
	DOREPLIFETIME(AGearCache, bOpen);
}

void AGearCache::BeginPlay()
{
	Super::BeginPlay();
	UpdateLook();
	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(CheckTimer, this, &ThisClass::CheckPickup, CheckInterval, true);
	}
}

void AGearCache::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bOpen && GetNetMode() != NM_DedicatedServer)
	{
		// A slow turn and bob, so the gear reads as something to take.
		Item->AddRelativeRotation(FRotator(0.f, 60.f * DeltaSeconds, 0.f));
		const float Bob = 12.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 2.f);
		Item->SetRelativeLocation(FVector(0.f, 0.f, ItemHeight + Bob));
	}
}

void AGearCache::UpdateLook()
{
	if (UStaticMesh* Mesh = LoadChestMesh(bOpen))
	{
		Chest->SetStaticMesh(Mesh);
		Chest->SetRelativeTransform(FTransform::Identity);
	}
	if (bOpen && Gear != EHeroGear::Count)
	{
		if (UStaticMesh* Mesh = HeroGear::LoadMesh(Gear))
		{
			Item->SetStaticMesh(Mesh);
			Item->SetRelativeScale3D(FVector::OneVector);
		}
		Item->SetHiddenInGame(false);
	}
}

void AGearCache::Setup(EHeroGear InGear, bool bHard, bool bGuarded)
{
	if (!HasAuthority())
	{
		return;
	}
	HiddenGear = InGear;

	UArmySubsystem* Army = GetWorld()->GetSubsystem<UArmySubsystem>();
	if (!Army || !bGuarded)
	{
		return;
	}
	const UHeroGearSettings& Settings = UHeroGearSettings::Get();
	const int32 Count = (bHard ? Settings.HardGuardCount : Settings.GuardCount) + (bHard ? 1 : 0);
	for (int32 i = 0; i < Count; ++i)
	{
		// An arc across the front, the champion of a hard spot in the middle of it.
		const bool bChampion = bHard && i == Count / 2;
		const float Yaw = Count > 1 ? FMath::Lerp(-70.f, 70.f, static_cast<float>(i) / (Count - 1)) : 0.f;
		const FRotator Facing(0.f, GetActorRotation().Yaw + Yaw, 0.f);
		FVector At = GetActorLocation() + Facing.Vector() * Settings.GuardRing;
		FindGround(GetWorld(), At);
		const float Scale = bChampion ? AGearGuardChampion::BodyScale : 1.f;
		const FTransform Transform(Facing, At + FVector(0.f, 0.f, 95.f * Scale), FVector(Scale));
		UClass* Class = bChampion ? AGearGuardChampion::StaticClass() : AGearGuard::StaticClass();
		if (AGearGuard* Guard = Cast<AGearGuard>(Army->SpawnUnitForTeam(HeroRTSTeams::Neutral, Class, Transform)))
		{
			Guard->SetPost(Guard->GetActorLocation(), Facing);
			Guards.Add(Guard);
		}
	}
}

int32 AGearCache::GetLivingGuards() const
{
	int32 Alive = 0;
	for (const AGearGuard* Guard : Guards)
	{
		Alive += (IsValid(Guard) && !Guard->IsDead()) ? 1 : 0;
	}
	return Alive;
}

AHeroCharacter* AGearCache::FindTaker() const
{
	AHeroCharacter* Best = nullptr;
	float BestDistance = UHeroGearSettings::Get().PickupRadius;
	for (TActorIterator<AHeroCharacter> It(GetWorld()); It; ++It)
	{
		const AHeroRTSPlayerState* Player = It->GetPlayerState<AHeroRTSPlayerState>();
		const float Distance = FVector::Dist2D(It->GetActorLocation(), GetActorLocation());
		if (Player && !It->IsDead() && !Player->HasGear(Gear) && Distance <= BestDistance)
		{
			BestDistance = Distance;
			Best = *It;
		}
	}
	return Best;
}

void AGearCache::CheckPickup()
{
	if (!HasAuthority() || HiddenGear == EHeroGear::Count || IsActorBeingDestroyed())
	{
		return;
	}
	if (!bOpen)
	{
		if (GetLivingGuards() > 0)
		{
			return;
		}
		Gear = HiddenGear;
		bOpen = true;
		UpdateLook();
		ForceNetUpdate();
		UE_LOG(LogHeroRTS, Log, TEXT("%s is open: %s"), *GetName(), *HeroGear::GetName(Gear).ToString());
		return; // seen for a moment before anyone takes it
	}

	const AHeroRTSGameMode* GameMode = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>();
	if (GameMode && GameMode->IsMatchOver())
	{
		return;
	}
	if (const AHeroCharacter* Hero = FindTaker())
	{
		AHeroRTSPlayerState* Player = Hero->GetPlayerState<AHeroRTSPlayerState>();
		Player->GrantGear(Gear);
		UE_LOG(LogHeroRTS, Log, TEXT("%s picked up %s"), *Player->GetPlayerName(), *HeroGear::GetName(Gear).ToString());
		Destroy();
	}
}

int32 AGearCache::SpawnAll(UWorld* World, const FVector& Origin, const FVector& Forward, FRandomStream& Random)
{
	const UHeroGearSettings& Settings = UHeroGearSettings::Get();
	if (!World || !Settings.bSpawnGear)
	{
		return 0;
	}

	struct FSpot
	{
		FTransform Transform;
		bool bHard = false;
		/** Never left empty while there is gear to go round. */
		bool bAlways = false;
	};
	TArray<FSpot> Spots;
	bool bMapHasSpots = false;
	auto AddSpot = [World, &Spots](FVector At, float Yaw, bool bHard, bool bAlways)
	{
		if (FindGround(World, At))
		{
			Spots.Add({ FTransform(FRotator(0.f, Yaw, 0.f), At), bHard, bAlways });
		}
	};
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		const bool bHard = It->ActorHasTag(HeroGear::HardSpotTag);
		if (bHard || It->ActorHasTag(HeroGear::SpotTag))
		{
			bMapHasSpots = true;
			AddSpot(It->GetActorLocation(), It->GetActorRotation().Yaw, bHard, bHard || It->ActorHasTag(HeroGear::HomeSpotTag));
		}
	}
	if (!bMapHasSpots)
	{
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
		for (const FVector2D& Offset : Settings.FallbackSpots)
		{
			const FVector At = Origin + Forward * Offset.X + Right * Offset.Y;
			AddSpot(At, (Origin - At).Rotation().Yaw, false, true);
		}
	}

	// More spots than gear: a random choice stays empty, but never a hard one or a base's own.
	for (int32 i = Spots.Num() - 1; i > 0; --i)
	{
		Spots.Swap(i, Random.RandRange(0, i));
	}
	Spots.StableSort([](const FSpot& A, const FSpot& B) { return A.bAlways && !B.bAlways; });

	const TArray<EHeroGear> Deck = HeroGear::MakeShuffledDeck(Random);
	int32 Placed = 0;
	for (int32 i = 0; i < FMath::Min(Spots.Num(), Deck.Num()); ++i)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AGearCache* Cache = World->SpawnActor<AGearCache>(AGearCache::StaticClass(), Spots[i].Transform, Params))
		{
			Cache->Setup(Deck[i], Spots[i].bHard);
			++Placed;
		}
	}
	UE_LOG(LogHeroRTS, Log, TEXT("Placed %d gear chests (%s)"), Placed, bMapHasSpots ? TEXT("map spots") : TEXT("fallback spots"));
	return Placed;
}
