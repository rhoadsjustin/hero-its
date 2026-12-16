#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GenericTeamAgentInterface.h"
#include "Game/HeroRTSTypes.h"
#include "HeroUnit.generated.h"

class AHeroRTSPlayerState;
class AHeroUnit;
class UHeroCharacterArtComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/** What a unit is currently told to do. */
UENUM(BlueprintType)
enum class EHeroUnitOrderType : uint8
{
	/** Standing still; attacks enemies that come within aggro range. */
	Idle,
	/** Walking to a point; ignores enemies until it gets there. */
	Move,
	/** Chasing and hitting one target until it dies or the order changes. */
	Attack
};

/** The current order. Server only; not replicated. */
struct FHeroUnitOrder
{
	EHeroUnitOrderType Type = EHeroUnitOrderType::Idle;
	FVector Location = FVector::ZeroVector;
	TWeakObjectPtr<AActor> Target;
	/** True when the unit picked the target itself while idle (it gives up if the target runs off). */
	bool bAutoAcquired = false;
	/** Goes up with every new order so the AI knows to re-path. */
	int32 Serial = 0;
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnHeroUnitDied, AHeroUnit* /*Unit*/, AController* /*Killer*/);

/**
 * The milestone 1 army unit: a melee soldier trained at the barracks.
 *
 * Owned by a player (AHeroRTSPlayerState) and fights for that player's team. All orders, damage
 * and death are server-only; health, team and owner replicate so clients can draw them.
 * Stats are config (DefaultGame.ini, [/Script/HeroRTS.HeroUnit]), so they can be tuned without code.
 *
 * Visuals are engine basic shapes tinted by team, until art exists.
 */
UCLASS(Config = Game)
class HERORTS_API AHeroUnit : public ACharacter, public IGenericTeamAgentInterface
{
	GENERATED_BODY()

public:
	AHeroUnit();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent,
		AController* EventInstigator, AActor* DamageCauser) override;

	// IGenericTeamAgentInterface
	virtual FGenericTeamId GetGenericTeamId() const override { return FGenericTeamId(TeamId); }
	/** Server only. Same as SetTeamId; lets buildings set the team without including this header. */
	virtual void SetGenericTeamId(const FGenericTeamId& NewTeamId) override { SetTeamId(NewTeamId.GetId()); }

	// --- Ownership and team (server writes) ---

	/** Server only. Gives the unit to a player and copies that player's team. */
	void SetOwningPlayer(AHeroRTSPlayerState* NewOwner);

	/** Server only. For units with no owning player (enemy stand-ins, tests). */
	void SetTeamId(uint8 NewTeamId);

	UFUNCTION(BlueprintPure, Category = "Unit")
	AHeroRTSPlayerState* GetOwningPlayer() const { return OwningPlayer; }

	UFUNCTION(BlueprintPure, Category = "Unit")
	uint8 GetTeamId() const { return TeamId; }

	// --- Orders (server) ---

	/** Server only. Walk to Location. Returns false if the unit can't take orders (dead). */
	bool OrderMove(const FVector& Location);

	/** Server only. Attack Target. Returns false for friendly, undamageable or missing targets. */
	bool OrderAttack(AActor* Target, bool bAutoAcquired = false);

	/** Server only. Drop the current order and stand still. */
	void OrderStop();

	const FHeroUnitOrder& GetOrder() const { return Order; }

	// --- Health ---

	UFUNCTION(BlueprintPure, Category = "Unit")
	float GetHealth() const { return Health; }

	UFUNCTION(BlueprintPure, Category = "Unit")
	float GetMaxHealth() const { return MaxHealth; }

	UFUNCTION(BlueprintPure, Category = "Unit")
	bool IsDead() const { return bDead; }

	/** Is this actor a live target? True for anything damageable; for units, also not dead. */
	static bool IsAliveTarget(const AActor* Actor);

	// --- Local selection visuals ---

	/** Local only. Shows or hides the selection ring. */
	void SetSelectedVisual(bool bSelected);

	// --- Stats (config) ---

	float GetAttackDamage() const { return AttackDamage; }

	/** Damage of the next hit, after buffs. Override point for War Cry and similar effects. */
	virtual float GetOutgoingDamage() const { return AttackDamage; }
	float GetAttackRange() const { return AttackRange; }
	float GetAttackCooldown() const { return AttackCooldown; }
	float GetAggroRange() const { return AggroRange; }

	/** Fires on the server when the unit dies. Killer may be null. */
	FOnHeroUnitDied OnUnitDied;

protected:
	virtual void PostInitProperties() override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void Die(AController* Killer);
	void ApplyTeamColor();
	void ApplyDeadState();

	UFUNCTION()
	void OnRep_TeamId() { ApplyTeamColor(); }

	UFUNCTION()
	void OnRep_Dead() { ApplyDeadState(); }

	UPROPERTY(VisibleAnywhere, Category = "Unit")
	TObjectPtr<UStaticMeshComponent> Body;

	/** Skinned model and animations (Content/Art/Characters/Soldier). Cosmetic only. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Art")
	TObjectPtr<UHeroCharacterArtComponent> ArtComponent;

	UPROPERTY(VisibleAnywhere, Category = "Unit")
	TObjectPtr<UStaticMeshComponent> SelectionRing;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BodyMaterial;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Unit")
	TObjectPtr<AHeroRTSPlayerState> OwningPlayer;

	UPROPERTY(ReplicatedUsing = OnRep_TeamId, BlueprintReadOnly, Category = "Unit")
	uint8 TeamId = 255;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Unit")
	float Health = 0.f;

	UPROPERTY(ReplicatedUsing = OnRep_Dead, BlueprintReadOnly, Category = "Unit")
	bool bDead = false;

	FHeroUnitOrder Order;

	// --- Tuning. GUESS: all first-pass values. ---

	UPROPERTY(Config, EditDefaultsOnly, Category = "Unit|Stats")
	float MaxHealth = 120.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Unit|Stats")
	float AttackDamage = 12.f;

	/** Reach from the unit's edge to the target's edge, in cm. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Unit|Stats")
	float AttackRange = 150.f;

	/** Seconds between hits. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Unit|Stats")
	float AttackCooldown = 1.2f;

	/** An idle unit attacks enemies this close, in cm. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Unit|Stats")
	float AggroRange = 900.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Unit|Stats")
	float MoveSpeed = 450.f;

	/** Seconds the body stays after death. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Unit|Stats")
	float CorpseLifeSpan = 2.f;
};
