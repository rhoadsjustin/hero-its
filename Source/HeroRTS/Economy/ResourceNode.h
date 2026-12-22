#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/HeroRTSTypes.h"
#include "ResourceNode.generated.h"

class UCapsuleComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * A tree, a stone deposit, or anything else workers gather from. Holds a finite amount of one
 * resource; when it runs out it is destroyed. Only the server harvests.
 *
 * Default starting amounts come from config ([/Script/HeroRTS.ResourceNode] in DefaultGame.ini);
 * a placed node can override its own amount with StartingAmount.
 *
 * The actor's origin is on the ground. A capsule round the trunk (or rock) blocks movement; the
 * model itself only answers clicks and cursor traces, so units walk under branches and the hero's
 * camera isn't pushed in by them.
 */
UCLASS(Config = Game)
class HERORTS_API AResourceNode : public AActor
{
	GENERATED_BODY()

public:
	AResourceNode();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostInitializeComponents() override;
	virtual void OnConstruction(const FTransform& Transform) override;

	UFUNCTION(BlueprintPure, Category = "Resources")
	EHeroResource GetResourceType() const { return ResourceType; }

	UFUNCTION(BlueprintPure, Category = "Resources")
	int32 GetRemaining() const { return Remaining; }

	UFUNCTION(BlueprintPure, Category = "Resources")
	bool IsDepleted() const { return Remaining <= 0; }

	/** Server only. Takes up to Requested from the node and returns what was taken. Destroys the node when empty. */
	int32 Harvest(int32 Requested);

	/** Sets the type before the node is spawned into play (spawners and tests). */
	void SetResourceType(EHeroResource NewType);

	/** How close (cm, centre to centre, 2D) a worker stands to gather: just outside the model. */
	float GetGatherDistance() const;

	/** Server only. Sets the amount left, for spawners and tests. */
	void SetRemaining(int32 NewRemaining);

	/** Nearest node of a type that still has resources, or any type when bAnyType. Null if none within MaxDistance. */
	static AResourceNode* FindNearest(const UWorld* World, const FVector& From, EHeroResource Type, bool bAnyType, float MaxDistance);

protected:
	UPROPERTY(VisibleAnywhere, Category = "Resources")
	TObjectPtr<USceneComponent> Ground;

	/** What movement and pathfinding go around. */
	UPROPERTY(VisibleAnywhere, Category = "Resources")
	TObjectPtr<UCapsuleComponent> Trunk;

	UPROPERTY(VisibleAnywhere, Category = "Resources")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Placeholder when no model is configured. */
	UPROPERTY()
	TObjectPtr<UStaticMesh> PlaceholderMesh;

	/** Models to choose from; each node picks one by where it stands, the same on every machine. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Resources")
	TArray<TSoftObjectPtr<UStaticMesh>> WoodMeshes;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Resources")
	TArray<TSoftObjectPtr<UStaticMesh>> StoneMeshes;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Resources")
	float WoodGatherDistance = 190.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Resources")
	float StoneGatherDistance = 220.f;

	/** Model and blocking size for ResourceType. */
	void RefreshLook();

	UFUNCTION()
	void OnRep_ResourceType() { RefreshLook(); }

	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_ResourceType, Category = "Resources")
	EHeroResource ResourceType = EHeroResource::Wood;

	/** Per-node override. 0 or less uses the config default for the resource type. */
	UPROPERTY(EditAnywhere, Category = "Resources")
	int32 StartingAmount = 0;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Resources")
	int32 DefaultWoodAmount = 300;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Resources")
	int32 DefaultStoneAmount = 200;

	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "Resources")
	int32 Remaining = 0;
};
