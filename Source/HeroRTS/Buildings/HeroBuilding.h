#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/HeroRTSTypes.h"
#include "HeroBuilding.generated.h"

class AController;
class AHeroBuilding;
class AHeroRTSPlayerState;
class UBoxComponent;
class UStaticMesh;
class UStaticMeshComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnHeroBuildingEvent, AHeroBuilding*);
/** A building fell. Instigator is the controller credited with the kill (may be null). */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnHeroBuildingKilled, AHeroBuilding*, AController*);

/**
 * Base for every placed structure: town hall, barracks, tower.
 *
 * Health is game state and lives here (server writes, Health replicates). How a building looks
 * when it falls is kept apart: on destruction the building hides its mesh and spawns
 * DestroyedVisualClass, which is where a Chaos geometry collection actor goes later. Nothing in
 * this class depends on Chaos, so the destruction visuals can change without touching the rules.
 *
 * Numbers (cost, health, size) are Config properties: see the [/Script/HeroRTS.<Class>]
 * sections in Config/DefaultGame.ini.
 */
UCLASS(Abstract, Config = Game)
class HERORTS_API AHeroBuilding : public AActor
{
	GENERATED_BODY()

public:
	AHeroBuilding();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
		AController* EventInstigator, AActor* DamageCauser) override;

	/** Server only. Ties the building to a player and copies that player's team. */
	void SetOwningPlayer(AHeroRTSPlayerState* InOwner);

	AHeroRTSPlayerState* GetOwningPlayer() const { return OwningPlayer; }

	UFUNCTION(BlueprintPure, Category = "Building")
	uint8 GetTeamId() const { return TeamId; }

	/** Server only. For buildings placed in the level (the enemy town hall) with no owning player. */
	void SetTeamId(uint8 NewTeamId);

	UFUNCTION(BlueprintPure, Category = "Building")
	float GetHealth() const { return Health; }

	UFUNCTION(BlueprintPure, Category = "Building")
	float GetMaxHealth() const { return MaxHealth; }

	UFUNCTION(BlueprintPure, Category = "Building")
	bool IsDestroyed() const { return Health <= 0.f; }

	/** Standing but below full health. A destroyed building can't be repaired. */
	UFUNCTION(BlueprintPure, Category = "Building")
	bool NeedsRepair() const { return !IsDestroyed() && Health < MaxHealth; }

	/** Server only. Adds up to Amount health (never past full, never to a destroyed building). Returns what was added. */
	float Repair(float Amount);

	const FResourceAmount& GetCost() const { return Cost; }

	/** The model a building class uses, or null when it has none. */
	static UStaticMesh* GetArtMeshOf(TSubclassOf<AHeroBuilding> BuildingClass);

	/** Half size of the building's box, in cm. Placement checks use the same box. */
	const FVector& GetFootprintExtent() const { return FootprintExtent; }

	/** Cost read from the class defaults, for the placement ghost and checks before spawning. */
	static FResourceAmount GetCostOf(TSubclassOf<AHeroBuilding> BuildingClass);
	static FVector GetFootprintOf(TSubclassOf<AHeroBuilding> BuildingClass);

	/** Fires on the server and on clients whenever Health changes. */
	FOnHeroBuildingEvent OnHealthChanged;

	/** Fires once, on the server and on clients, when Health reaches zero. */
	FOnHeroBuildingEvent OnBuildingDestroyed;

	/**
	 * Server: fires once for every building that is destroyed, with the killer's controller.
	 * Progression binds this to AHeroRTSGameMode::ReportKill for XP and the win check.
	 */
	static FOnHeroBuildingKilled OnAnyBuildingDestroyed;

protected:
	/** Server: Health just reached zero. Subclasses stop their work here. */
	virtual void HandleDestroyedOnServer();

	/** Everywhere: start the "falling down" look. Separate from the rules on purpose. */
	virtual void PlayDestructionVisuals();

	UFUNCTION()
	void OnRep_Health(float OldHealth);

	void ApplyFootprint();

	/** Tints the art mesh's "Team" material slot with the building's team colour. */
	void ApplyTeamColor();

	UPROPERTY(VisibleAnywhere, Category = "Building")
	TObjectPtr<UBoxComponent> Box;

	UPROPERTY(VisibleAnywhere, Category = "Building")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(ReplicatedUsing = OnRep_Health, BlueprintReadOnly, Category = "Building")
	float Health = 0.f;

	/** Set in the level for pre-placed buildings (the enemy town hall); copied from the owner otherwise. */
	UPROPERTY(Replicated, EditAnywhere, BlueprintReadOnly, Category = "Building")
	uint8 TeamId = 0;

	UPROPERTY(Replicated)
	TObjectPtr<AHeroRTSPlayerState> OwningPlayer;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Building")
	float MaxHealth = 1000.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Building")
	FResourceAmount Cost;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Building")
	FVector FootprintExtent = FVector(300.f, 300.f, 250.f);

	/**
	 * The building's model (Content/Art/Buildings), origin at the centre of the footprint on the
	 * ground, front facing +X. Empty or missing = the engine cube stretched to the footprint.
	 */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Art")
	TSoftObjectPtr<UStaticMesh> ArtMesh;

	/** The cube used when there is no art. */
	UPROPERTY()
	TObjectPtr<UStaticMesh> PlaceholderMesh;

	/**
	 * Optional actor spawned where the building stood when it is destroyed. Meant for a
	 * Blueprint holding a Chaos geometry collection. Empty means "just disappear".
	 */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Destruction")
	TSoftClassPtr<AActor> DestroyedVisualClass;

	/** Seconds the actor stays after destruction, so visuals and late damage events settle. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Destruction")
	float RemoveAfterDestroyedSeconds = 5.f;

	/** GUESS: buildings ignore damage from their own team (no friendly fire on structures). */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Building")
	bool bIgnoreFriendlyDamage = true;

	bool bDestructionPlayed = false;
};
