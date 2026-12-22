#include "Progression/ProgressionStandIns.h"

#include "Abilities/WarlordCombatLibrary.h"
#include "Abilities/WarlordCombatSettings.h"
#include "Art/HeroCharacterArtComponent.h"
#include "Buildings/HeroTownHall.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "Hero/HeroCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Units/HeroUnit.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/HeroRTSGameMode.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/Controller.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Progression/HeroRTSProgressionSettings.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"


AProgressionStandIn::AProgressionStandIn()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Body->SetCanEverAffectNavigation(true);
	Body->bFillCollisionUnderneathForNavmesh = true; // otherwise the hollow inside counts as floor
	RootComponent = Body;
}

void AProgressionStandIn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AProgressionStandIn, Health);
	DOREPLIFETIME(AProgressionStandIn, MaxHealth);
	DOREPLIFETIME(AProgressionStandIn, bDead);
}

void AProgressionStandIn::BeginPlay()
{
	Super::BeginPlay();
	HomeTransform = GetActorTransform();
	if (HasAuthority())
	{
		if (MaxHealth <= 0.f)
		{
			MaxHealth = GetDefaultMaxHealth();
		}
		Health = MaxHealth;
	}
}

float AProgressionStandIn::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || bDead || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	// No friendly fire on stand-ins.
	if (EventInstigator)
	{
		if (const AHeroRTSPlayerState* PS = EventInstigator->GetPlayerState<AHeroRTSPlayerState>())
		{
			if (PS->GetTeamId() == TeamId)
			{
				return 0.f;
			}
		}
	}

	if (IsStructure())
	{
		// Same rule as real buildings: heroes are poor at knocking down walls.
		DamageAmount *= UWarlordCombatLibrary::GetBuildingDamageMultiplier(DamageCauser);
	}
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	Health = FMath::Max(0.f, Health - Applied);
	if (Health <= 0.f)
	{
		bDead = true;
		SetDeadVisuals(true);
		if (AHeroRTSGameMode* GM = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
		{
			GM->ReportKill(this, EventInstigator);
		}
		OnDied(EventInstigator);
	}
	return Applied;
}

void AProgressionStandIn::Revive()
{
	if (!HasAuthority())
	{
		return;
	}
	SetActorTransform(HomeTransform, false, nullptr, ETeleportType::ResetPhysics);
	Health = MaxHealth;
	bDead = false;
	SetDeadVisuals(false);
}

void AProgressionStandIn::SetDeadVisuals(bool bIsDead)
{
	// Hidden and collision replicate, so clients see the same. Chaos visuals belong to Buildings/.
	SetActorHiddenInGame(bIsDead);
	SetActorEnableCollision(!bIsDead);
}

// --- Town hall ---

AEnemyTownHallStandIn::AEnemyTownHallStandIn()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Body->SetStaticMesh(Cube.Object);
	}
	Body->SetRelativeScale3D(FVector(6.f, 6.f, 4.f)); // 6 m x 6 m x 4 m block

	Model = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Model"));
	Model->SetupAttachment(Body);
	Model->SetUsingAbsoluteScale(true);
	Model->SetRelativeLocation(FVector(0.f, 0.f, -50.f)); // the bottom of the 100 cm cube
	Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Model->SetCanEverAffectNavigation(false);
}

void AEnemyTownHallStandIn::BeginPlay()
{
	Super::BeginPlay();
	if (AHeroRTSGameMode* GM = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
	{
		GM->RegisterTownHall(this, TeamId);
	}
	if (UStaticMesh* Art = AHeroBuilding::GetArtMeshOf(AHeroTownHall::StaticClass()))
	{
		Model->SetStaticMesh(Art);
		// The model fills the player's 10 m footprint; shrink it to this block.
		const float Footprint = AHeroBuilding::GetFootprintOf(AHeroTownHall::StaticClass()).X;
		Model->SetRelativeScale3D(FVector(Footprint > 0.f ? Body->GetRelativeScale3D().X * 50.f / Footprint : 1.f));
		UHeroCharacterArtComponent::ApplyTeamColor(Model, UHeroCharacterArtComponent::TeamColor(TeamId));
		Body->SetVisibility(false);
	}
}

float AEnemyTownHallStandIn::GetDefaultMaxHealth() const
{
	return GetDefault<UHeroRTSProgressionSettings>()->EnemyTownHallHealth;
}

// --- Enemy hero ---

AEnemyHeroStandIn::AEnemyHeroStandIn()
{
	PrimaryActorTick.bCanEverTick = true;
	Body->SetMobility(EComponentMobility::Movable);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		Body->SetStaticMesh(Cylinder.Object);
	}
	Body->SetRelativeScale3D(FVector(1.f, 1.f, 2.f)); // hero sized, a little bulkier than the player's

	Model = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Model"));
	Model->SetupAttachment(Body);
	Model->SetUsingAbsoluteScale(true);
	Model->SetRelativeLocation(FVector(0.f, 0.f, -50.f)); // the bottom of the 100 cm cylinder
	Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	auto MakeHeld = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* Held = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Held->SetupAttachment(Model);
		Held->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return Held;
	};
	Weapon = MakeHeld(TEXT("Weapon"));
	Shield = MakeHeld(TEXT("Shield"));

	ArtComponent = CreateDefaultSubobject<UHeroCharacterArtComponent>(TEXT("Art"));
	ArtComponent->Art = FHeroCharacterArtSet::ForCharacter(TEXT("Warlord"));
	ArtComponent->bFollowOwnerAge = false;
	ArtComponent->AddPlaceholder(Body);
}

void AEnemyHeroStandIn::SetDeadVisuals(bool bIsDead)
{
	GetWorldTimerManager().ClearTimer(HideTimer);
	ArtComponent->SetDead(bIsDead);
	if (bIsDead && ArtComponent->IsArtApplied())
	{
		// Fall first, then disappear. Collision goes at once so nobody fights the body.
		SetActorEnableCollision(false);
		GetWorldTimerManager().SetTimer(HideTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { SetActorHiddenInGame(true); }), 3.f, false);
		return;
	}
	Super::SetDeadVisuals(bIsDead);
}

AActor* AEnemyHeroStandIn::FindCombatTarget() const
{
	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	const FVector Home = HomeTransform.GetLocation();
	AActor* Best = nullptr;
	float BestDistSq = FMath::Square(Settings->EnemyHeroAggroRange);
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		APawn* Pawn = *It;
		if (!IsValid(Pawn) || !Pawn->CanBeDamaged())
		{
			continue;
		}
		uint8 PawnTeam = 255;
		if (const AHeroCharacter* Hero = Cast<AHeroCharacter>(Pawn))
		{
			if (Hero->IsDead())
			{
				continue;
			}
			PawnTeam = Hero->GetGenericTeamId().GetId();
		}
		else if (const AHeroUnit* Unit = Cast<AHeroUnit>(Pawn))
		{
			if (Unit->IsDead())
			{
				continue;
			}
			PawnTeam = Unit->GetTeamId();
		}
		else
		{
			continue;
		}
		if (PawnTeam == 255 || PawnTeam == TeamId)
		{
			continue;
		}
		const float DistSq = FVector::DistSquared2D(Home, Pawn->GetActorLocation());
		if (DistSq <= BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Pawn;
		}
	}
	return Best;
}

void AEnemyHeroStandIn::StepToward(const FVector& Goal, float DeltaSeconds)
{
	FVector To = Goal - GetActorLocation();
	To.Z = 0.f;
	const float Step = GetDefault<UHeroRTSProgressionSettings>()->EnemyHeroMoveSpeed * DeltaSeconds;
	if (To.Size() <= 1.f || Step <= 0.f)
	{
		return;
	}
	const FVector Move = To.GetClampedToMaxSize(Step);
	SetActorRotation(To.Rotation());
	// Swept, so it stops against walls, buildings and whoever it is fighting.
	AddActorWorldOffset(Move, /*bSweep*/ true);
}

void AEnemyHeroStandIn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority() || bDead || UWarlordCombatLibrary::IsStunned(this))
	{
		return;
	}
	const UHeroRTSProgressionSettings* Settings = GetDefault<UHeroRTSProgressionSettings>();
	const FVector Home = HomeTransform.GetLocation();

	RetargetTimer -= DeltaSeconds;
	AActor* Target = CombatTarget.Get();
	const bool bTargetGone = !Target || !AHeroUnit::IsAliveTarget(Target)
		|| (Target->IsA<AHeroCharacter>() && CastChecked<AHeroCharacter>(Target)->IsDead())
		|| FVector::Dist2D(Home, Target->GetActorLocation()) > Settings->EnemyHeroLeashRange;
	if (bTargetGone || RetargetTimer <= 0.f)
	{
		RetargetTimer = 0.5f;
		Target = FindCombatTarget();
		CombatTarget = Target;
	}

	if (!Target)
	{
		// Nothing to fight: walk home.
		if (FVector::Dist2D(GetActorLocation(), Home) > 50.f)
		{
			StepToward(Home, DeltaSeconds);
		}
		return;
	}

	const float Edge = FMath::Max(0.f, FVector::Dist2D(GetActorLocation(), Target->GetActorLocation())
		- GetSimpleCollisionRadius() - Target->GetSimpleCollisionRadius());
	if (Edge > Settings->EnemyHeroAttackRange)
	{
		StepToward(Target->GetActorLocation(), DeltaSeconds);
		return;
	}

	const FVector Face = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (!Face.IsNearlyZero())
	{
		SetActorRotation(Face.Rotation());
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastAttackTime >= Settings->EnemyHeroAttackInterval)
	{
		LastAttackTime = Now;
		ArtComponent->PlayAction(EHeroArtAction::Attack);
		// No controller: kills by the enemy hero give nobody XP.
		UGameplayStatics::ApplyDamage(Target, Settings->EnemyHeroDamage, nullptr, this, UDamageType::StaticClass());
	}
}

void AEnemyHeroStandIn::BeginPlay()
{
	Super::BeginPlay();
	if (ArtComponent->ApplyArt())
	{
		const FWarlordWeaponStats& Gear = UWarlordCombatSettings::Get().GetWeaponForAge(EFactionAge::Age1);
		Weapon->SetStaticMesh(Gear.WeaponMesh.LoadSynchronous());
		Shield->SetStaticMesh(Gear.ShieldMesh.LoadSynchronous());
		ArtComponent->AttachToBone(Weapon, TEXT("weapon_r"));
		ArtComponent->AttachToBone(Shield, TEXT("shield_l"));
	}
	if (AHeroRTSGameMode* GM = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
	{
		GM->RegisterHero(this, TeamId, nullptr);
	}
}

void AEnemyHeroStandIn::Revive()
{
	Super::Revive();
	if (AHeroRTSGameMode* GM = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
	{
		GM->RegisterHero(this, TeamId, nullptr);
	}
}

float AEnemyHeroStandIn::GetDefaultMaxHealth() const
{
	return GetDefault<UHeroRTSProgressionSettings>()->EnemyHeroHealth;
}

// --- Target dummy ---

ATargetDummy::ATargetDummy()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (Cylinder.Succeeded())
	{
		Body->SetStaticMesh(Cylinder.Object);
	}
	Body->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.8f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	// The shapes' own default is the grey grid material, which has no colour to set.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	auto AddPart = [this](const TCHAR* Name, UStaticMesh* Mesh, const FVector& HeightInBody, const FVector& Size)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Body);
		Part->SetUsingAbsoluteScale(true);
		Part->SetRelativeLocation(HeightInBody);
		Part->SetRelativeScale3D(Size);
		Part->SetStaticMesh(Mesh);
		Part->SetMaterial(0, Paint.Object);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Parts.Add(Part);
	};
	// Heights are in the Body's own space: -50 is the ground and 50 the top.
	AddPart(TEXT("Post"), Cylinder.Object, FVector(0.f, 0.f, -8.f), FVector(0.14f, 0.14f, 1.5f));
	AddPart(TEXT("Torso"), Cylinder.Object, FVector(0.f, 0.f, 8.f), FVector(0.42f, 0.42f, 0.65f));
	AddPart(TEXT("Arms"), Cube.Object, FVector(0.f, 0.f, 18.f), FVector(0.1f, 1.3f, 0.1f));
	AddPart(TEXT("Head"), Sphere.Object, FVector(0.f, 0.f, 38.f), FVector(0.32f));
}

void ATargetDummy::BeginPlay()
{
	Super::BeginPlay();
	const FLinearColor Straw(0.55f, 0.38f, 0.12f);
	const FLinearColor Timber(0.16f, 0.08f, 0.035f);
	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		if (UMaterialInstanceDynamic* Material = Parts[Index]->CreateDynamicMaterialInstance(0))
		{
			Material->SetVectorParameterValue(TEXT("Color"), Index % 2 == 0 ? Timber : Straw);
		}
	}
	Body->SetVisibility(false);
}

float ATargetDummy::GetDefaultMaxHealth() const
{
	return GetDefault<UHeroRTSProgressionSettings>()->TargetDummyHealth;
}

void ATargetDummy::OnDied(AController* Killer)
{
	const float Delay = GetDefault<UHeroRTSProgressionSettings>()->TargetDummyRespawnDelay;
	GetWorldTimerManager().SetTimer(ReviveTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { Revive(); }), FMath::Max(Delay, 0.1f), false);
}
