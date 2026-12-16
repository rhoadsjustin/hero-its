#include "Units/HeroUnit.h"

#include "Abilities/WarlordCombatLibrary.h"
#include "Art/HeroCharacterArtComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "Game/HeroRTSGameMode.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HeroRTS.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "Units/ArmySubsystem.h"
#include "Units/HeroUnitAIController.h"
#include "Units/UnitTeams.h"

namespace HeroUnitVisuals
{
	// GUESS: team colours until factions have art. Index = team id.
	static const FLinearColor TeamColors[] = {
		FLinearColor(0.1f, 0.35f, 1.f),  // team 0: blue
		FLinearColor(0.9f, 0.1f, 0.1f),  // team 1: red
		FLinearColor(0.1f, 0.8f, 0.2f),  // team 2: green
		FLinearColor(0.9f, 0.8f, 0.1f),  // team 3: yellow
	};

	FLinearColor ColorFor(uint8 TeamId)
	{
		return static_cast<int32>(TeamId) < static_cast<int32>(UE_ARRAY_COUNT(TeamColors)) ? TeamColors[TeamId] : FLinearColor(0.5f, 0.5f, 0.5f);
	}
}

AHeroUnit::AHeroUnit()
{
	bReplicates = true;
	SetNetUpdateFrequency(20.f);

	AIControllerClass = AHeroUnitAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	GetCapsuleComponent()->InitCapsuleSize(40.f, 90.f);
	// Command view clicks trace the Visibility channel; units must block it to be selectable.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 540.f, 0.f);
	// Units walk around each other instead of stacking on one point.
	Move->bUseRVOAvoidance = true;
	Move->AvoidanceConsiderationRadius = 300.f;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	// Placeholder body: a 70 cm wide, 180 cm tall cylinder filling the capsule.
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(GetCapsuleComponent());
	Body->SetRelativeScale3D(FVector(0.7f, 0.7f, 1.8f));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCanEverAffectNavigation(false);

	SelectionRing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SelectionRing"));
	SelectionRing->SetupAttachment(GetCapsuleComponent());
	SelectionRing->SetRelativeLocation(FVector(0.f, 0.f, -88.f));
	SelectionRing->SetRelativeScale3D(FVector(1.1f, 1.1f, 0.02f));
	SelectionRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SelectionRing->SetCanEverAffectNavigation(false);
	SelectionRing->SetCastShadow(false);
	SelectionRing->SetHiddenInGame(true);

	if (CylinderMesh.Succeeded())
	{
		Body->SetStaticMesh(CylinderMesh.Object);
		SelectionRing->SetStaticMesh(CylinderMesh.Object);
	}
	if (ShapeMaterial.Succeeded())
	{
		Body->SetMaterial(0, ShapeMaterial.Object);
		SelectionRing->SetMaterial(0, ShapeMaterial.Object);
	}

	// Skinned soldier model from Content/Art; the placeholder cylinder stays if it is missing.
	ArtComponent = CreateDefaultSubobject<UHeroCharacterArtComponent>(TEXT("Art"));
	ArtComponent->Art = FHeroCharacterArtSet::ForCharacter(TEXT("Soldier"));
	ArtComponent->AddPlaceholder(Body);
}

void AHeroUnit::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AHeroUnit, OwningPlayer);
	DOREPLIFETIME(AHeroUnit, TeamId);
	DOREPLIFETIME(AHeroUnit, Health);
	DOREPLIFETIME(AHeroUnit, bDead);
}

void AHeroUnit::PostInitializeComponents()
{
	// Spawned by a building with the player's controller (or player state) as Owner: adopt that
	// player so the unit counts toward their army and fights for their team. This must run before
	// Super, which spawns the AI controller and makes it the Owner instead.
	if (HasAuthority() && !OwningPlayer)
	{
		AHeroRTSPlayerState* FromOwner = Cast<AHeroRTSPlayerState>(GetOwner());
		if (const AController* OwnerController = Cast<AController>(GetOwner()))
		{
			FromOwner = OwnerController->GetPlayerState<AHeroRTSPlayerState>();
		}
		if (FromOwner)
		{
			SetOwningPlayer(FromOwner);
		}
	}

	Super::PostInitializeComponents();

	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
}

void AHeroUnit::PostInitProperties()
{
	Super::PostInitProperties();

	// Config values (MaxHealth) are in place by now. PostInitializeComponents would be too late
	// for worlds that never initialise actors for play, such as the automation test worlds.
	Health = MaxHealth;
}

void AHeroUnit::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		// Units placed in the level or spawned without the subsystem still count.
		if (UArmySubsystem* Army = GetWorld()->GetSubsystem<UArmySubsystem>())
		{
			Army->RegisterUnit(this);
		}
	}
	ApplyTeamColor();

	if (UMaterialInstanceDynamic* RingMaterial = SelectionRing->CreateDynamicMaterialInstance(0))
	{
		RingMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.2f, 1.f, 0.3f));
	}
}

void AHeroUnit::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority())
	{
		if (UArmySubsystem* Army = GetWorld()->GetSubsystem<UArmySubsystem>())
		{
			Army->UnregisterUnit(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AHeroUnit::SetOwningPlayer(AHeroRTSPlayerState* NewOwner)
{
	if (!HasAuthority())
	{
		return;
	}
	OwningPlayer = NewOwner;
	SetTeamId(NewOwner ? NewOwner->GetTeamId() : HeroRTSTeams::NoTeam);
}

void AHeroUnit::SetTeamId(uint8 NewTeamId)
{
	if (!HasAuthority())
	{
		return;
	}
	TeamId = NewTeamId;
	ApplyTeamColor();
}

void AHeroUnit::ApplyTeamColor()
{
	if (!BodyMaterial && Body->GetMaterial(0))
	{
		BodyMaterial = Body->CreateDynamicMaterialInstance(0);
	}
	if (BodyMaterial)
	{
		BodyMaterial->SetVectorParameterValue(TEXT("Color"), HeroUnitVisuals::ColorFor(TeamId));
	}
}

void AHeroUnit::SetSelectedVisual(bool bSelected)
{
	SelectionRing->SetHiddenInGame(!bSelected || bDead);
}

// ---------------------------------------------------------------------------------------------
// Orders
// ---------------------------------------------------------------------------------------------

bool AHeroUnit::OrderMove(const FVector& Location)
{
	if (!HasAuthority() || bDead)
	{
		return false;
	}
	Order.Type = EHeroUnitOrderType::Move;
	Order.Location = Location;
	Order.Target.Reset();
	Order.bAutoAcquired = false;
	++Order.Serial;
	return true;
}

bool AHeroUnit::OrderAttack(AActor* Target, bool bAutoAcquired)
{
	if (!HasAuthority() || bDead || Target == this || !IsAliveTarget(Target)
		|| !HeroRTSTeams::CanAttack(TeamId, Target))
	{
		return false;
	}
	Order.Type = EHeroUnitOrderType::Attack;
	Order.Location = Target->GetActorLocation();
	Order.Target = Target;
	Order.bAutoAcquired = bAutoAcquired;
	++Order.Serial;
	return true;
}

void AHeroUnit::OrderStop()
{
	if (!HasAuthority())
	{
		return;
	}
	Order.Type = EHeroUnitOrderType::Idle;
	Order.Target.Reset();
	Order.bAutoAcquired = false;
	++Order.Serial;
}

bool AHeroUnit::IsAliveTarget(const AActor* Actor)
{
	if (!IsValid(Actor) || Actor->IsActorBeingDestroyed() || !Actor->CanBeDamaged())
	{
		return false;
	}
	const AHeroUnit* Unit = Cast<AHeroUnit>(Actor);
	return !Unit || !Unit->IsDead();
}

// ---------------------------------------------------------------------------------------------
// Damage and death
// ---------------------------------------------------------------------------------------------

float AHeroUnit::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || bDead || !CanBeDamaged() || DamageAmount <= 0.f)
	{
		return 0.f;
	}

	// No friendly fire. GUESS: the handoff doesn't say; cleave and splash would otherwise hit allies.
	const uint8 AttackerTeam = HeroRTSTeams::GetTeamOf(DamageCauser) != HeroRTSTeams::NoTeam
		? HeroRTSTeams::GetTeamOf(DamageCauser)
		: HeroRTSTeams::GetTeamOf(EventInstigator);
	if (AttackerTeam != HeroRTSTeams::NoTeam && AttackerTeam == TeamId)
	{
		return 0.f;
	}

	// AActor's version (point/radial handling and OnTakeAnyDamage), skipping APawn's game mode check
	// so units work in any world; the checks above already cover authority and damageability.
	const float Applied = AActor::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	Health = FMath::Max(0.f, Health - Applied);

	// Hit back when struck while idle, so units don't stand there taking hits.
	if (Health > 0.f && Order.Type == EHeroUnitOrderType::Idle)
	{
		// Prefer the attacking pawn over its weapon or projectile.
		AActor* Attacker = (EventInstigator && EventInstigator->GetPawn()) ? EventInstigator->GetPawn() : DamageCauser;
		OrderAttack(Attacker, /*bAutoAcquired*/ true);
	}

	if (Health <= 0.f)
	{
		Die(EventInstigator);
	}
	return Applied;
}

void AHeroUnit::Die(AController* Killer)
{
	bDead = true;
	Order = FHeroUnitOrder{ EHeroUnitOrderType::Idle, FVector::ZeroVector, nullptr, false, Order.Serial + 1 };
	SetCanBeDamaged(false);

	if (UArmySubsystem* Army = GetWorld()->GetSubsystem<UArmySubsystem>())
	{
		Army->UnregisterUnit(this);
		Army->OnAnyUnitDied.Broadcast(this, Killer);
	}

	UE_LOG(LogHeroRTS, Log, TEXT("%s (team %d) died, killed by %s"), *GetName(), TeamId, *GetNameSafe(Killer));
	OnUnitDied.Broadcast(this, Killer);

	// Shared rule: every damageable actor reports its own death once, for XP and the win check.
	if (AHeroRTSGameMode* GameMode = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
	{
		GameMode->ReportKill(this, Killer);
	}

	ApplyDeadState();
	DetachFromControllerPendingDestroy();
	SetLifeSpan(CorpseLifeSpan);
}

void AHeroUnit::ApplyDeadState()
{
	if (!bDead)
	{
		return;
	}
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SelectionRing->SetHiddenInGame(true);
	if (ArtComponent)
	{
		ArtComponent->SetDead(true);
	}
	// Placeholder death: tip the body over.
	Body->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
	Body->SetRelativeLocation(FVector(0.f, 0.f, -60.f));
}

float AHeroUnit::GetOutgoingDamage() const
{
	// War Cry (and any later damage buff) scales the base hit.
	return AttackDamage * UWarlordCombatLibrary::GetOutgoingDamageMultiplier(this);
}
