#include "Hero/HeroCharacter.h"

#include "AbilitySystemComponent.h"
#include "Abilities/WarlordAbilities.h"
#include "Abilities/WarlordAttributeSet.h"
#include "Abilities/WarlordCombatLibrary.h"
#include "Abilities/WarlordCombatSettings.h"
#include "Abilities/WarlordGameplayTags.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraComponent.h"
#include "Art/HeroCharacterArtComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Feedback/HeroFeedbackSubsystem.h"
#include "Game/HeroRTSGameMode.h"
#include "Game/HeroRTSPlayerState.h"
#include "Gear/HeroGear.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** Below the controller's contexts (priority 0 and 1), so command view keys win while it is up. */
	constexpr int32 CombatContextPriority = -1;

	constexpr float SwingCosmeticSeconds = 0.25f;
	constexpr float BashCosmeticSeconds = 0.3f;
}

AHeroCharacter::AHeroCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.f);

	// Controller rotation drives the camera, not the body (template behaviour).
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 500.f, 0.f);
	Move->JumpZVelocity = 700.f;
	Move->AirControl = 0.35f;
	Move->MaxWalkSpeed = 500.f;
	Move->MinAnalogWalkSpeed = 20.f;
	Move->BrakingDecelerationWalking = 2000.f;
	Move->BrakingDecelerationFalling = 1500.f;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	// Back, up and to the right, so the hero does not hide what they are fighting.
	CameraBoom->TargetArmLength = 480.f;
	CameraBoom->SocketOffset = FVector(0.f, 90.f, 70.f);
	CameraBoom->bUsePawnControlRotation = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	CylinderMesh = CylinderFinder.Succeeded() ? CylinderFinder.Object : nullptr;
	CubeMesh = CubeFinder.Succeeded() ? CubeFinder.Object : nullptr;

	PlaceholderBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderBody"));
	PlaceholderBody->SetupAttachment(RootComponent);
	PlaceholderBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlaceholderBody->SetRelativeScale3D(FVector(0.84f, 0.84f, 1.92f)); // 1m cylinder -> capsule size
	PlaceholderBody->SetStaticMesh(CylinderMesh);

	// PLACEHOLDER weapon and shield, attached to the capsule. With a skeletal mesh, attach them
	// to hand sockets instead (for example hand_r and lowerarm_l on the UE5 mannequin).
	WeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMesh"));
	WeaponMesh->SetupAttachment(RootComponent);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ShieldMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShieldMesh"));
	ShieldMesh->SetupAttachment(RootComponent);
	ShieldMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	AbilitySystem->SetIsReplicated(true);
	AbilitySystem->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	Attributes = CreateDefaultSubobject<UWarlordAttributeSet>(TEXT("Attributes"));

	// Skinned Warlord model from Content/Art; the placeholder cylinder stays if it is missing.
	ArtComponent = CreateDefaultSubobject<UHeroCharacterArtComponent>(TEXT("Art"));
	ArtComponent->Art = FHeroCharacterArtSet::ForCharacter(TEXT("Warlord"));
	// The hero's armour follows WeaponAge (ApplyWeaponForAge), not the player state directly.
	ArtComponent->bFollowOwnerAge = false;
	ArtComponent->AddPlaceholder(PlaceholderBody);

	ApplyWeaponArt();
}

void AHeroCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AHeroCharacter, bIsDead);
}

// ---------------------------------------------------------------------------------------------
// Movement (from the controller)
// ---------------------------------------------------------------------------------------------

void AHeroCharacter::MoveInput(const FVector2D& Axis)
{
	if (!Controller || bIsDead || UWarlordCombatLibrary::IsStunned(this))
	{
		return;
	}

	const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
	const FRotationMatrix YawMatrix(YawRotation);
	AddMovementInput(YawMatrix.GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(YawMatrix.GetUnitAxis(EAxis::Y), Axis.X);
}

void AHeroCharacter::LookInput(const FVector2D& Axis)
{
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(Axis.Y);
}

// ---------------------------------------------------------------------------------------------
// Ability system setup
// ---------------------------------------------------------------------------------------------

UAbilitySystemComponent* AHeroCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void AHeroCharacter::BeginPlay()
{
	Super::BeginPlay();
	InitCombat();
	if (ArtComponent && ArtComponent->ApplyArt())
	{
		ApplyWeaponArt(); // weapon and shield move from the capsule into the hands
	}
	if (AHeroRTSPlayerState* PS = GetPlayerState<AHeroRTSPlayerState>())
	{
		BindToPlayerState(PS);
	}
}

void AHeroCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	InitCombat();
	BindToPlayerState(GetPlayerState<AHeroRTSPlayerState>());
}

void AHeroCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	InitCombat();
	BindToPlayerState(GetPlayerState<AHeroRTSPlayerState>());
}

void AHeroCharacter::InitCombat()
{
	if (!AbilitySystem)
	{
		return;
	}
	AbilitySystem->InitAbilityActorInfo(this, this);
	if (Attributes && !AbilitySystem->GetSet<UWarlordAttributeSet>())
	{
		AbilitySystem->AddAttributeSetSubobject(Attributes.Get());
	}

	if (HasAuthority() && !bAbilitiesGranted)
	{
		bAbilitiesGranted = true;

		const float MaxHealth = UWarlordCombatSettings::Get().MaxHealth;
		AbilitySystem->SetNumericAttributeBase(UWarlordAttributeSet::GetMaxHealthAttribute(), MaxHealth);
		AbilitySystem->SetNumericAttributeBase(UWarlordAttributeSet::GetHealthAttribute(), MaxHealth);

		GrantAbility(UWarlordAbility_Attack::StaticClass(), EWarlordAbilityInput::Attack);
		GrantAbility(UWarlordAbility_Block::StaticClass(), EWarlordAbilityInput::Block);
		GrantAbility(UWarlordAbility_ShieldBash::StaticClass(), EWarlordAbilityInput::ShieldBash);
		UpdateWarCryGrant();
	}
}

void AHeroCharacter::GrantAbility(TSubclassOf<UGameplayAbility> AbilityClass, EWarlordAbilityInput Input)
{
	if (AbilitySystem && HasAuthority() && !AbilitySystem->FindAbilitySpecFromClass(AbilityClass))
	{
		AbilitySystem->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, static_cast<int32>(Input), this));
	}
}

void AHeroCharacter::UpdateWarCryGrant()
{
	if (!AbilitySystem || !HasAuthority() || !bAbilitiesGranted)
	{
		return;
	}
	const bool bUnlocked = WeaponAge >= UWarlordCombatSettings::Get().WarCryUnlockAge;
	if (bUnlocked && !WarCryHandle.IsValid())
	{
		WarCryHandle = AbilitySystem->GiveAbility(FGameplayAbilitySpec(UWarlordAbility_WarCry::StaticClass(), 1,
			static_cast<int32>(EWarlordAbilityInput::WarCry), this));
	}
	else if (!bUnlocked && WarCryHandle.IsValid())
	{
		AbilitySystem->ClearAbility(WarCryHandle);
		WarCryHandle = FGameplayAbilitySpecHandle();
	}
}

float AHeroCharacter::GetHealth() const
{
	return Attributes ? Attributes->GetHealth() : 0.f;
}

float AHeroCharacter::GetMaxHealth() const
{
	return Attributes ? Attributes->GetMaxHealth() : 0.f;
}

// ---------------------------------------------------------------------------------------------
// Faction age and weapons
// ---------------------------------------------------------------------------------------------

void AHeroCharacter::BindToPlayerState(AHeroRTSPlayerState* InPlayerState)
{
	if (BoundPlayerState.Get() == InPlayerState)
	{
		return;
	}
	if (AHeroRTSPlayerState* Old = BoundPlayerState.Get())
	{
		Old->OnFactionAgeChanged.Remove(AgeChangedHandle);
		AgeChangedHandle.Reset();
		Old->OnGearChanged.Remove(GearChangedHandle);
		GearChangedHandle.Reset();
	}
	BoundPlayerState = InPlayerState;
	if (InPlayerState)
	{
		AgeChangedHandle = InPlayerState->OnFactionAgeChanged.AddUObject(this, &AHeroCharacter::HandleFactionAgeChanged);
		GearChangedHandle = InPlayerState->OnGearChanged.AddUObject(this, &AHeroCharacter::HandleGearChanged);
		ApplyWeaponForAge(InPlayerState->GetFactionAge());
		UpdateMaxHealth(); // a respawned hero keeps its gear
	}
}

void AHeroCharacter::HandleGearChanged(AHeroRTSPlayerState* InPlayerState, EHeroGear Added)
{
	UpdateMaxHealth();
}

void AHeroCharacter::UpdateMaxHealth()
{
	if (!HasAuthority() || !AbilitySystem || !bAbilitiesGranted || bIsDead)
	{
		return;
	}
	const float NewMax = UWarlordCombatSettings::Get().MaxHealth + HeroGear::GetBonusHealth(BoundPlayerState.Get());
	const float Gained = NewMax - GetMaxHealth();
	if (FMath::IsNearlyZero(Gained))
	{
		return;
	}
	const float NewHealth = FMath::Clamp(GetHealth() + FMath::Max(0.f, Gained), 1.f, NewMax);
	AbilitySystem->SetNumericAttributeBase(UWarlordAttributeSet::GetMaxHealthAttribute(), NewMax);
	AbilitySystem->SetNumericAttributeBase(UWarlordAttributeSet::GetHealthAttribute(), NewHealth);
}

void AHeroCharacter::HandleFactionAgeChanged(AHeroRTSPlayerState* InPlayerState)
{
	if (InPlayerState)
	{
		ApplyWeaponForAge(InPlayerState->GetFactionAge());
	}
}

EFactionAge AHeroCharacter::GetFactionAge() const
{
	if (const AHeroRTSPlayerState* PS = BoundPlayerState.Get())
	{
		return PS->GetFactionAge();
	}
	if (const AHeroRTSPlayerState* PS = GetPlayerState<AHeroRTSPlayerState>())
	{
		return PS->GetFactionAge();
	}
	return EFactionAge::Age1;
}

const FWarlordWeaponStats& AHeroCharacter::GetCurrentWeaponStats() const
{
	return UWarlordCombatSettings::Get().GetWeaponForAge(WeaponAge);
}

bool AHeroCharacter::HasShieldEquipped() const
{
	return ShieldMesh && ShieldMesh->GetStaticMesh() != nullptr;
}

void AHeroCharacter::ApplyWeaponForAge(EFactionAge Age)
{
	const bool bChanged = WeaponAge != Age;
	WeaponAge = Age;
	if (ArtComponent)
	{
		ArtComponent->SetAge(Age); // armour per age; before the weapons re-attach to the new mesh
	}
	if (bChanged)
	{
		// A new weapon starts a fresh combo.
		LastComboIndex = -1;
		ApplyWeaponArt();
	}
	UpdateWarCryGrant();
}

void AHeroCharacter::ApplyWeaponArt()
{
	if (!WeaponMesh || !ShieldMesh)
	{
		return;
	}

	const FWarlordWeaponStats* Stats = HasAnyFlags(RF_ClassDefaultObject) ? nullptr : &GetCurrentWeaponStats();
	UStaticMesh* WeaponArt = Stats ? Stats->WeaponMesh.LoadSynchronous() : nullptr;
	UStaticMesh* ShieldArt = Stats ? Stats->ShieldMesh.LoadSynchronous() : nullptr;

	// PLACEHOLDER shapes, in capsule space (X forward, Y right). Basic shapes are 100 cm.
	if (WeaponAge == EFactionAge::Age1)
	{
		// Iron sword: a long thin blade. Round shield: a flat disc facing forward.
		WeaponMesh->SetStaticMesh(WeaponArt ? WeaponArt : CubeMesh.Get());
		WeaponMesh->SetRelativeTransform(WeaponArt ? FTransform(FVector(30.f, 45.f, 10.f))
			: FTransform(FRotator::ZeroRotator, FVector(30.f, 45.f, 40.f), FVector(0.05f, 0.1f, 0.9f)));
		ShieldMesh->SetStaticMesh(ShieldArt ? ShieldArt : CylinderMesh.Get());
		ShieldMesh->SetRelativeTransform(ShieldArt ? FTransform(FVector(35.f, -40.f, 10.f))
			: FTransform(FRotator(90.f, 0.f, 0.f), FVector(35.f, -40.f, 10.f), FVector(0.6f, 0.6f, 0.06f)));
	}
	else if (WeaponAge >= EFactionAge::Age3)
	{
		// Two-handed warhammer: a long haft with a heavy block on top. No shield.
		WeaponMesh->SetStaticMesh(WeaponArt ? WeaponArt : CubeMesh.Get());
		WeaponMesh->SetRelativeTransform(WeaponArt ? FTransform(FVector(30.f, 45.f, 10.f))
			: FTransform(FRotator::ZeroRotator, FVector(35.f, 40.f, 70.f), FVector(0.3f, 0.3f, 0.3f)));
		ShieldMesh->SetStaticMesh(nullptr);
	}
	else
	{
		// Steel war axe: a broad head. Kite shield: a tall, narrow board.
		WeaponMesh->SetStaticMesh(WeaponArt ? WeaponArt : CubeMesh.Get());
		WeaponMesh->SetRelativeTransform(WeaponArt ? FTransform(FVector(30.f, 45.f, 10.f))
			: FTransform(FRotator::ZeroRotator, FVector(30.f, 50.f, 60.f), FVector(0.4f, 0.08f, 0.35f)));
		ShieldMesh->SetStaticMesh(ShieldArt ? ShieldArt : CubeMesh.Get());
		ShieldMesh->SetRelativeTransform(ShieldArt ? FTransform(FVector(35.f, -40.f, 10.f))
			: FTransform(FRotator::ZeroRotator, FVector(35.f, -40.f, 0.f), FVector(0.06f, 0.55f, 1.0f)));
	}

	// With the skinned model on, the weapon and shield ride the hand and forearm bones.
	if (ArtComponent && ArtComponent->IsArtApplied())
	{
		if (WeaponArt)
		{
			ArtComponent->AttachToBone(WeaponMesh, TEXT("weapon_r"));
		}
		if (ShieldArt)
		{
			ArtComponent->AttachToBone(ShieldMesh, TEXT("shield_l"));
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Combo
// ---------------------------------------------------------------------------------------------

int32 AHeroCharacter::ComputeNextComboIndex(double Now, double InLastSwingTime, int32 InLastComboIndex, const FWarlordWeaponStats& Weapon)
{
	const int32 ComboLength = FMath::Max(1, Weapon.ComboDamage.Num());
	if (InLastComboIndex < 0 || Now - InLastSwingTime > Weapon.ComboWindow)
	{
		return 0;
	}
	return (InLastComboIndex + 1) % ComboLength;
}

bool AHeroCharacter::CanStartSwing() const
{
	const UWorld* World = GetWorld();
	return World && !bIsDead && World->GetTimeSeconds() - LastSwingTime >= GetCurrentWeaponStats().SwingInterval;
}

int32 AHeroCharacter::GetNextComboIndex() const
{
	const UWorld* World = GetWorld();
	return ComputeNextComboIndex(World ? World->GetTimeSeconds() : 0.0, LastSwingTime, LastComboIndex, GetCurrentWeaponStats());
}

int32 AHeroCharacter::StartSwing()
{
	const int32 Index = GetNextComboIndex();
	LastComboIndex = Index;
	LastSwingTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	SwingCosmeticTime = SwingCosmeticSeconds;
	UHeroFeedbackSubsystem::SwingAt(this);
	if (ArtComponent)
	{
		ArtComponent->PlayAction(EHeroArtAction::Attack);
	}

	const FWarlordWeaponStats& Weapon = GetCurrentWeaponStats();
	if (Weapon.ComboMontages.IsValidIndex(Index))
	{
		if (UAnimMontage* Montage = Weapon.ComboMontages[Index].LoadSynchronous())
		{
			PlayAnimMontage(Montage);
		}
	}
	return Index;
}

// ---------------------------------------------------------------------------------------------
// Cosmetics
// ---------------------------------------------------------------------------------------------

void AHeroCharacter::PlayShieldBashCosmetic()
{
	BashCosmeticTime = BashCosmeticSeconds;
	UHeroFeedbackSubsystem::ShieldBashAt(this);
	if (ArtComponent)
	{
		ArtComponent->PlayAction(EHeroArtAction::Bash);
	}
}

void AHeroCharacter::PlayWarCryCosmetic()
{
	UHeroFeedbackSubsystem::WarCryAt(this, UWarlordCombatSettings::Get().WarCryRadius);
	if (ArtComponent)
	{
		ArtComponent->PlayAction(EHeroArtAction::WarCry);
	}
}

void AHeroCharacter::TickHealthRegen(float DeltaSeconds)
{
	if (!HasAuthority() || bIsDead || !AbilitySystem)
	{
		return;
	}
	TimeSinceHurt += DeltaSeconds;
	const UWarlordCombatSettings& Settings = UWarlordCombatSettings::Get();
	const float Missing = GetMaxHealth() - GetHealth();
	if (Missing > 0.f && TimeSinceHurt >= Settings.HealthRegenDelay)
	{
		const float Healed = FMath::Min(Missing, Settings.HealthRegenPerSecond * DeltaSeconds);
		AbilitySystem->ApplyModToAttribute(UWarlordAttributeSet::GetHealthAttribute(), EGameplayModOp::Additive, Healed);
	}
}

void AHeroCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickHealthRegen(DeltaSeconds);

	// PLACEHOLDER animation: the weapon sweeps across the front; the shield punches forward.
	// Not needed once the skinned model is on: its own animations swing the weapon.
	const bool bHasModel = ArtComponent && ArtComponent->IsArtApplied();
	if (!bHasModel && (SwingCosmeticTime > 0.f || BashCosmeticTime > 0.f))
	{
		SwingCosmeticTime = FMath::Max(0.f, SwingCosmeticTime - DeltaSeconds);
		BashCosmeticTime = FMath::Max(0.f, BashCosmeticTime - DeltaSeconds);
		ApplyWeaponArt();

		if (SwingCosmeticTime > 0.f)
		{
			const float Alpha = 1.f - SwingCosmeticTime / SwingCosmeticSeconds;
			const float Yaw = FMath::Lerp(60.f, -60.f, Alpha);
			WeaponMesh->SetRelativeLocation(FRotator(0.f, -Yaw, 0.f).RotateVector(WeaponMesh->GetRelativeLocation()));
			WeaponMesh->AddRelativeRotation(FRotator(-70.f, 0.f, 0.f));
		}
		if (BashCosmeticTime > 0.f)
		{
			const float Push = FMath::Sin(PI * (1.f - BashCosmeticTime / BashCosmeticSeconds)) * 40.f;
			ShieldMesh->AddRelativeLocation(FVector(Push, 20.f, 0.f));
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Damage, death, team
// ---------------------------------------------------------------------------------------------

float AHeroCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || bIsDead || !AbilitySystem)
	{
		return 0.f;
	}

	float Damage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (Damage <= 0.f)
	{
		return 0.f;
	}

	if (AbilitySystem->HasMatchingGameplayTag(WarlordTags::State_Blocking))
	{
		const AActor* Source = DamageCauser ? DamageCauser : (EventInstigator ? EventInstigator->GetPawn() : nullptr);
		const UWarlordCombatSettings& Settings = UWarlordCombatSettings::Get();
		if (!Source || UWarlordCombatLibrary::IsInFrontArc(this, Source->GetActorLocation(), Settings.BlockArcDegrees))
		{
			Damage *= Settings.BlockDamageTaken;
		}
	}

	TimeSinceHurt = 0.f;
	AbilitySystem->ApplyModToAttribute(UWarlordAttributeSet::GetHealthAttribute(), EGameplayModOp::Additive, -Damage);

	if (GetHealth() <= 0.f)
	{
		Die(EventInstigator);
	}
	return Damage;
}

bool AHeroCharacter::ShouldTakeDamage(float Damage, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) const
{
	return HasAuthority() && CanBeDamaged() && !bIsDead && Damage != 0.f;
}

void AHeroCharacter::Die(AController* Killer)
{
	if (bIsDead)
	{
		return;
	}
	bIsDead = true;
	ApplyDeadState();
	OnHeroDied.Broadcast(this, Killer);

	// The game rules award XP, respawn the hero while its town hall stands, and check for a winner.
	// They unpossess the body and set its life span, so the hero is never destroyed here.
	if (AHeroRTSGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AHeroRTSGameMode>() : nullptr)
	{
		GameMode->ReportKill(this, Killer);
	}
}

void AHeroCharacter::OnRep_IsDead()
{
	if (bIsDead)
	{
		ApplyDeadState();
	}
}

void AHeroCharacter::ApplyDeadState()
{
	SetCanBeDamaged(false);
	if (ArtComponent)
	{
		ArtComponent->SetDead(true);
	}
	if (AbilitySystem)
	{
		AbilitySystem->CancelAllAbilities();
		AbilitySystem->AddLooseGameplayTag(WarlordTags::State_Dead);
	}
	GetCharacterMovement()->DisableMovement();
}

FGenericTeamId AHeroCharacter::GetGenericTeamId() const
{
	if (const AHeroRTSPlayerState* PS = BoundPlayerState.IsValid() ? BoundPlayerState.Get() : GetPlayerState<AHeroRTSPlayerState>())
	{
		return FGenericTeamId(PS->GetTeamId());
	}
	return FGenericTeamId::NoTeam;
}

// ---------------------------------------------------------------------------------------------
// Combat input
// ---------------------------------------------------------------------------------------------

void AHeroCharacter::BuildCombatInput()
{
	if (CombatContext)
	{
		return;
	}

	auto MakeAction = [this](const TCHAR* Name)
	{
		UInputAction* Action = NewObject<UInputAction>(this, FName(Name));
		Action->ValueType = EInputActionValueType::Boolean;
		return Action;
	};
	AttackAction = MakeAction(TEXT("IA_Attack"));
	BlockAction = MakeAction(TEXT("IA_Block"));
	ShieldBashAction = MakeAction(TEXT("IA_ShieldBash"));
	WarCryAction = MakeAction(TEXT("IA_WarCry"));

	// GUESS: keyboard and mouse: left click attack, hold right click block, Q Shield Bash, F War Cry.
	// Xbox pad: X attack, hold LT block, RB Shield Bash, Y War Cry.
	// Third person only: SetCombatInputActive takes this context away in command view, where the
	// same buttons select, order and train.
	CombatContext = NewObject<UInputMappingContext>(this, TEXT("IMC_WarlordCombat"));
	CombatContext->MapKey(AttackAction, EKeys::LeftMouseButton);
	CombatContext->MapKey(AttackAction, EKeys::Gamepad_FaceButton_Left);
	CombatContext->MapKey(BlockAction, EKeys::RightMouseButton);
	CombatContext->MapKey(BlockAction, EKeys::Gamepad_LeftTrigger);
	CombatContext->MapKey(ShieldBashAction, EKeys::Q);
	CombatContext->MapKey(ShieldBashAction, EKeys::Gamepad_RightShoulder);
	CombatContext->MapKey(WarCryAction, EKeys::F);
	CombatContext->MapKey(WarCryAction, EKeys::Gamepad_FaceButton_Top);
}

void AHeroCharacter::NotifyControllerChanged()
{
	// A player who leaves this body (death, then a fresh hero at respawn) must not keep its
	// combat bindings: they would map the same keys to this dead hero's actions and swallow
	// them before the new hero's bindings see them.
	if (const APlayerController* OldPC = Cast<APlayerController>(PreviousController))
	{
		const ULocalPlayer* LocalPlayer = OldPC->GetLocalPlayer();
		UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
		if (Subsystem && CombatContext)
		{
			Subsystem->RemoveMappingContext(CombatContext);
		}
	}

	Super::NotifyControllerChanged();

	BuildCombatInput();
	SetCombatInputActive(!IsCommandViewActive());
}

void AHeroCharacter::SetCombatInputActive(bool bActive)
{
	BuildCombatInput();
	const APlayerController* PC = Cast<APlayerController>(Controller);
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Subsystem || !CombatContext)
	{
		return;
	}
	if (bActive && !Subsystem->HasMappingContext(CombatContext))
	{
		Subsystem->AddMappingContext(CombatContext, CombatContextPriority);
	}
	else if (!bActive && Subsystem->HasMappingContext(CombatContext))
	{
		// A block held while switching views still ends.
		ReleaseAbilityInput(EWarlordAbilityInput::Block);
		Subsystem->RemoveMappingContext(CombatContext);
	}
}

void AHeroCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	BuildCombatInput();
	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		Input->BindAction(AttackAction, ETriggerEvent::Started, this, &AHeroCharacter::OnAttackPressed);
		Input->BindAction(BlockAction, ETriggerEvent::Started, this, &AHeroCharacter::OnBlockPressed);
		Input->BindAction(BlockAction, ETriggerEvent::Completed, this, &AHeroCharacter::OnBlockReleased);
		Input->BindAction(ShieldBashAction, ETriggerEvent::Started, this, &AHeroCharacter::OnShieldBashPressed);
		Input->BindAction(WarCryAction, ETriggerEvent::Started, this, &AHeroCharacter::OnWarCryPressed);
	}
}

bool AHeroCharacter::IsCommandViewActive() const
{
	const AHeroRTSPlayerState* PS = GetPlayerState<AHeroRTSPlayerState>();
	return PS && PS->GetViewMode() == EHeroViewMode::Command;
}

void AHeroCharacter::PressAbilityInput(EWarlordAbilityInput Input)
{
	if (AbilitySystem)
	{
		AbilitySystem->AbilityLocalInputPressed(static_cast<int32>(Input));
	}
}

void AHeroCharacter::ReleaseAbilityInput(EWarlordAbilityInput Input)
{
	if (AbilitySystem)
	{
		AbilitySystem->AbilityLocalInputReleased(static_cast<int32>(Input));
	}
}

void AHeroCharacter::OnAttackPressed(const FInputActionValue& Value)
{
	if (!IsCommandViewActive())
	{
		PressAbilityInput(EWarlordAbilityInput::Attack);
	}
}

void AHeroCharacter::OnBlockPressed(const FInputActionValue& Value)
{
	if (!IsCommandViewActive())
	{
		PressAbilityInput(EWarlordAbilityInput::Block);
	}
}

void AHeroCharacter::OnBlockReleased(const FInputActionValue& Value)
{
	// Always release, so a block held while switching views still ends.
	ReleaseAbilityInput(EWarlordAbilityInput::Block);
}

void AHeroCharacter::OnShieldBashPressed(const FInputActionValue& Value)
{
	if (!IsCommandViewActive())
	{
		PressAbilityInput(EWarlordAbilityInput::ShieldBash);
	}
}

void AHeroCharacter::OnWarCryPressed(const FInputActionValue& Value)
{
	if (!IsCommandViewActive())
	{
		PressAbilityInput(EWarlordAbilityInput::WarCry);
	}
}
