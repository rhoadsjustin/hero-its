#include "Buildings/HeroBuilding.h"

#include "AI/NavigationSystemBase.h"
#include "Abilities/WarlordCombatLibrary.h"
#include "Art/HeroCharacterArtComponent.h"
#include "Buildings/BuildingTeams.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/HeroRTSGameMode.h"
#include "Game/HeroRTSPlayerState.h"
#include "HeroRTS.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

FOnHeroBuildingKilled AHeroBuilding::OnAnyBuildingDestroyed;

AHeroBuilding::AHeroBuilding()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetNetUpdateFrequency(10.f);

	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Box->SetCanEverAffectNavigation(true);
	Box->bFillCollisionUnderneathForNavmesh = true; // otherwise the hollow inside counts as floor
	RootComponent = Box;

	// The model from ArtMesh (set in Config/DefaultGame.ini), or the engine cube stretched to the
	// footprint when there is none. Collision is the box alone.
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Box);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetMobility(EComponentMobility::Movable); // its mesh is swapped at construction
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		PlaceholderMesh = Cube.Object;
		Mesh->SetStaticMesh(Cube.Object);
	}
}

void AHeroBuilding::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AHeroBuilding, Health);
	DOREPLIFETIME(AHeroBuilding, TeamId);
	DOREPLIFETIME(AHeroBuilding, OwningPlayer);
}

void AHeroBuilding::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Config values reach instances after the constructor, so size and health are set here.
	ApplyFootprint();
	if (HasAuthority() && Health <= 0.f && !bDestructionPlayed)
	{
		Health = MaxHealth;
	}
}

void AHeroBuilding::BeginPlay()
{
	Super::BeginPlay();
	ApplyTeamColor();
}

void AHeroBuilding::ApplyFootprint()
{
	Box->SetBoxExtent(FootprintExtent);
	// The new size came after the component joined the navigation system, so tell it again.
	FNavigationSystem::UpdateComponentData(*Box);
	if (UStaticMesh* Art = ArtMesh.IsNull() ? nullptr : ArtMesh.LoadSynchronous())
	{
		// Models are built to the footprint with their origin on the ground; the box is centred.
		Mesh->SetStaticMesh(Art);
		Mesh->SetRelativeScale3D(FVector::OneVector);
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, -FootprintExtent.Z));
		ApplyTeamColor();
		return;
	}
	// The engine cube is 100 cm wide and centred on its origin.
	Mesh->SetStaticMesh(PlaceholderMesh);
	Mesh->SetRelativeLocation(FVector::ZeroVector);
	Mesh->SetRelativeScale3D(FootprintExtent / 50.f);
}

void AHeroBuilding::ApplyTeamColor()
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		UHeroCharacterArtComponent::ApplyTeamColor(Mesh, UHeroCharacterArtComponent::TeamColor(TeamId));
	}
}

FResourceAmount AHeroBuilding::GetCostOf(TSubclassOf<AHeroBuilding> BuildingClass)
{
	const AHeroBuilding* CDO = BuildingClass ? BuildingClass->GetDefaultObject<AHeroBuilding>() : nullptr;
	return CDO ? CDO->Cost : FResourceAmount();
}

UStaticMesh* AHeroBuilding::GetArtMeshOf(TSubclassOf<AHeroBuilding> BuildingClass)
{
	const AHeroBuilding* CDO = BuildingClass ? BuildingClass->GetDefaultObject<AHeroBuilding>() : nullptr;
	return CDO && !CDO->ArtMesh.IsNull() ? CDO->ArtMesh.LoadSynchronous() : nullptr;
}

FVector AHeroBuilding::GetFootprintOf(TSubclassOf<AHeroBuilding> BuildingClass)
{
	const AHeroBuilding* CDO = BuildingClass ? BuildingClass->GetDefaultObject<AHeroBuilding>() : nullptr;
	return CDO ? CDO->FootprintExtent : FVector::ZeroVector;
}

void AHeroBuilding::SetOwningPlayer(AHeroRTSPlayerState* InOwner)
{
	if (!HasAuthority())
	{
		return;
	}
	OwningPlayer = InOwner;
	if (InOwner)
	{
		TeamId = InOwner->GetTeamId();
		ApplyTeamColor();
	}
}

void AHeroBuilding::SetTeamId(uint8 NewTeamId)
{
	if (HasAuthority())
	{
		TeamId = NewTeamId;
		ApplyTeamColor();
	}
}

float AHeroBuilding::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || IsDestroyed() || DamageAmount <= 0.f)
	{
		return 0.f;
	}

	if (bIgnoreFriendlyDamage)
	{
		uint8 AttackerTeam = 0;
		const bool bKnown = HeroBuildingTeams::GetTeamOf(EventInstigator, AttackerTeam)
			|| HeroBuildingTeams::GetTeamOf(DamageCauser, AttackerTeam);
		if (bKnown && AttackerTeam == TeamId)
		{
			return 0.f;
		}
	}

	// Heroes are poor at knocking down walls; their weapon decides how poor.
	DamageAmount *= UWarlordCombatLibrary::GetBuildingDamageMultiplier(DamageCauser);
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (Applied <= 0.f)
	{
		return 0.f;
	}

	const float OldHealth = Health;
	Health = FMath::Max(0.f, Health - Applied);
	ForceNetUpdate();
	OnHealthChanged.Broadcast(this);

	if (Health <= 0.f)
	{
		UE_LOG(LogHeroRTS, Log, TEXT("%s (team %d) destroyed by %s"), *GetName(), TeamId, *GetNameSafe(DamageCauser));
		HandleDestroyedOnServer();
		PlayDestructionVisuals();
		OnBuildingDestroyed.Broadcast(this);
		OnAnyBuildingDestroyed.Broadcast(this, EventInstigator);
		// XP for the killer, town hall loss and the win check.
		if (AHeroRTSGameMode* GameMode = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
		{
			GameMode->ReportKill(this, EventInstigator);
		}
	}
	return OldHealth - Health;
}

float AHeroBuilding::Repair(float Amount)
{
	if (!HasAuthority() || !NeedsRepair() || Amount <= 0.f)
	{
		return 0.f;
	}
	const float Added = FMath::Min(Amount, MaxHealth - Health);
	Health += Added;
	ForceNetUpdate();
	OnHealthChanged.Broadcast(this);
	return Added;
}

void AHeroBuilding::OnRep_Health(float OldHealth)
{
	OnHealthChanged.Broadcast(this);
	if (Health <= 0.f && OldHealth > 0.f)
	{
		PlayDestructionVisuals();
		OnBuildingDestroyed.Broadcast(this);
	}
}

void AHeroBuilding::HandleDestroyedOnServer()
{
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetLifeSpan(FMath::Max(0.1f, RemoveAfterDestroyedSeconds));
}

void AHeroBuilding::PlayDestructionVisuals()
{
	if (bDestructionPlayed)
	{
		return;
	}
	bDestructionPlayed = true;

	Mesh->SetVisibility(false);
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Visual only, never replicated: each machine spawns its own copy. Chaos destruction is
	// local-only in milestone 1 (handoff section 5).
	if (GetNetMode() != NM_DedicatedServer && !DestroyedVisualClass.IsNull())
	{
		if (UClass* VisualClass = DestroyedVisualClass.LoadSynchronous())
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Params.ObjectFlags |= RF_Transient;
			GetWorld()->SpawnActor<AActor>(VisualClass, GetActorTransform(), Params);
		}
	}
}
