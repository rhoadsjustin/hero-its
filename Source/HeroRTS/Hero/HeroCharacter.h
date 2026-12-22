#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "GameplayAbilitySpecHandle.h"
#include "GenericTeamAgentInterface.h"
#include "Game/HeroRTSTypes.h"
#include "HeroCharacter.generated.h"

class AHeroRTSPlayerState;
class UAbilitySystemComponent;
class UCameraComponent;
class UGameplayAbility;
class UHeroCharacterArtComponent;
class UInputAction;
class UInputMappingContext;
class USpringArmComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UWarlordAttributeSet;
struct FInputActionValue;
struct FWarlordWeaponStats;
enum class EHeroGear : uint8;
enum class EWarlordAbilityInput : uint8;

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnHeroDied, AHeroCharacter* /*Hero*/, AController* /*Killer*/);

/**
 * The player's hero, played in third person. Follows the UE5 third-person template layout
 * (spring arm + follow camera, rotate toward movement). Movement input is routed in by
 * AHeroPlayerController, which owns the switch between this view and command view.
 *
 * Milestone 1 class: the Warlord. Combat runs on the Gameplay Ability System:
 *   - Attack (light combo), Block (held), Shield Bash (stun) are granted on spawn.
 *   - War Cry is granted when the faction reaches Age 2.
 *   - The weapon set follows AHeroRTSPlayerState's faction age: Age 1 iron sword and round
 *     shield, Age 2 steel war axe and kite shield (wider swings that cleave).
 * Health lives in UWarlordAttributeSet and only the server changes it (in TakeDamage).
 * At zero health the hero is dead and OnHeroDied fires on the server; respawn is up to the game rules.
 */
UCLASS(Config = Game)
class HERORTS_API AHeroCharacter : public ACharacter, public IAbilitySystemInterface, public IGenericTeamAgentInterface
{
	GENERATED_BODY()

public:
	AHeroCharacter();

	/** Moves relative to the controller's yaw. X = right, Y = forward (template convention). */
	void MoveInput(const FVector2D& Axis);

	/** Turns the camera. X = yaw, Y = pitch. */
	void LookInput(const FVector2D& Axis);

	USpringArmComponent* GetCameraBoom() const { return CameraBoom; }
	UCameraComponent* GetFollowCamera() const { return FollowCamera; }

	// --- Ability system ---

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	const UWarlordAttributeSet* GetAttributes() const { return Attributes; }

	/**
	 * Sets up the ability system and, on the server, grants the starting abilities and full
	 * health. Safe to call more than once. Called from BeginPlay and PossessedBy.
	 */
	void InitCombat();

	/** Listens to this player state's faction age and applies the matching weapon now. */
	void BindToPlayerState(AHeroRTSPlayerState* InPlayerState);

	UFUNCTION(BlueprintPure, Category = "Warlord")
	float GetHealth() const;

	UFUNCTION(BlueprintPure, Category = "Warlord")
	float GetMaxHealth() const;

	UFUNCTION(BlueprintPure, Category = "Warlord")
	bool IsDead() const { return bIsDead; }

	/** Server only. Heals out of combat; Tick calls it. See HealthRegenDelay in the combat settings. */
	void TickHealthRegen(float DeltaSeconds);

	/** Server only. Fires once when health reaches zero. Killer may be null. */
	FOnHeroDied OnHeroDied;

	// --- Weapons ---

	/** The faction age whose weapon set the hero currently carries. */
	UFUNCTION(BlueprintPure, Category = "Warlord")
	EFactionAge GetWeaponAge() const { return WeaponAge; }

	/** The faction age from the player state (Age 1 if there is none). */
	EFactionAge GetFactionAge() const;

	const FWarlordWeaponStats& GetCurrentWeaponStats() const;

	/** False with the two-handed Age 3 warhammer, which leaves no hand for a shield. */
	bool HasShieldEquipped() const;

	/**
	 * Local. Adds or removes the combat key bindings (attack, block, Shield Bash, War Cry). The
	 * controller turns them off in command view so left click, X and Y only mean command actions
	 * there, and back on in third person.
	 */
	void SetCombatInputActive(bool bActive);

	/** Switches weapons, art and (on the server) War Cry to match Age. */
	void ApplyWeaponForAge(EFactionAge Age);

	// --- Combo state, used by the Attack ability ---

	bool CanStartSwing() const;

	/** Starts a swing now and returns its index in the combo (0-based). */
	int32 StartSwing();

	/** Which combo hit the next swing would be, if started now. */
	int32 GetNextComboIndex() const;

	/** World time of the last swing that started (-1000 before the first). */
	double GetLastSwingTime() const { return LastSwingTime; }

	/** Combo rule: the next hit if inside the window, else back to the first. Wraps after the last hit. */
	static int32 ComputeNextComboIndex(double Now, double LastSwingTime, int32 LastComboIndex, const FWarlordWeaponStats& Weapon);

	/** Server: a swing landed. For hit reactions and XP hooks later. */
	void NotifySwingHit(int32 ComboIndex, int32 NumTargets) {}

	// --- Cosmetics (local only, placeholder until animations exist) ---

	void PlayShieldBashCosmetic();
	void PlayWarCryCosmetic();

	// --- Damage and team ---

	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator,
		AActor* DamageCauser) override;

	/** Like APawn's, minus the "a game mode exists" check, so damage also works in test worlds. */
	virtual bool ShouldTakeDamage(float Damage, FDamageEvent const& DamageEvent, AController* EventInstigator,
		AActor* DamageCauser) const override;

	virtual FGenericTeamId GetGenericTeamId() const override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Tests and AI: activate an ability by its input slot as if the button was pressed/released. */
	void PressAbilityInput(EWarlordAbilityInput Input);
	void ReleaseAbilityInput(EWarlordAbilityInput Input);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_PlayerState() override;
	virtual void NotifyControllerChanged() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	void GrantAbility(TSubclassOf<UGameplayAbility> AbilityClass, EWarlordAbilityInput Input);
	void UpdateWarCryGrant();
	void HandleFactionAgeChanged(AHeroRTSPlayerState* InPlayerState);
	void HandleGearChanged(AHeroRTSPlayerState* InPlayerState, EHeroGear Added);
	/** Server: maximum health from the settings plus gear. Health goes up by as much as the maximum does. */
	void UpdateMaxHealth();
	void Die(AController* Killer);
	void ApplyDeadState();
	bool IsCommandViewActive() const;
	void ApplyWeaponArt();

	void OnAttackPressed(const FInputActionValue& Value);
	void OnBlockPressed(const FInputActionValue& Value);
	void OnBlockReleased(const FInputActionValue& Value);
	void OnShieldBashPressed(const FInputActionValue& Value);
	void OnWarCryPressed(const FInputActionValue& Value);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> FollowCamera;

	/**
	 * PLACEHOLDER: a plain capsule-sized cylinder so the hero is visible without template art.
	 * Make a Blueprint child, assign the Manny/Quinn skeletal mesh to Mesh, and hide this.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Placeholder")
	TObjectPtr<UStaticMeshComponent> PlaceholderBody;

	/** Right hand. Placeholder shape per age unless the weapon settings name a mesh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Warlord")
	TObjectPtr<UStaticMeshComponent> WeaponMesh;

	/** Left arm. Placeholder shape per age unless the weapon settings name a mesh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Warlord")
	TObjectPtr<UStaticMeshComponent> ShieldMesh;

	/** Puts the skinned Warlord model on the Mesh and animates it (Content/Art/Characters/Warlord). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UHeroCharacterArtComponent> ArtComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Warlord")
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	UPROPERTY()
	TObjectPtr<UWarlordAttributeSet> Attributes;

	UPROPERTY(ReplicatedUsing = OnRep_IsDead)
	bool bIsDead = false;

	UFUNCTION()
	void OnRep_IsDead();

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CylinderMesh;

	// --- Combat input, built in code like the controller's (no .uasset needed) ---

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> CombatContext;
	UPROPERTY(Transient) TObjectPtr<UInputAction> AttackAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> BlockAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ShieldBashAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> WarCryAction;

	void BuildCombatInput();

private:
	TWeakObjectPtr<AHeroRTSPlayerState> BoundPlayerState;
	FDelegateHandle AgeChangedHandle;
	FDelegateHandle GearChangedHandle;
	FGameplayAbilitySpecHandle WarCryHandle;

	EFactionAge WeaponAge = EFactionAge::Age1;
	bool bAbilitiesGranted = false;

	double LastSwingTime = -1000.0;
	/** Seconds since the hero last took damage. */
	float TimeSinceHurt = 0.f;
	int32 LastComboIndex = -1;

	/** Seconds left on the placeholder swing / bash animation. */
	float SwingCosmeticTime = 0.f;
	float BashCosmeticTime = 0.f;
};
