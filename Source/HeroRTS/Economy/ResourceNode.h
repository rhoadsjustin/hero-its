#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/HeroRTSTypes.h"
#include "ResourceNode.generated.h"

class UStaticMeshComponent;

/**
 * A tree, a stone deposit, or anything else workers gather from. Holds a finite amount of one
 * resource; when it runs out it is destroyed. Only the server harvests.
 *
 * Default starting amounts come from config ([/Script/HeroRTS.ResourceNode] in DefaultGame.ini);
 * a placed node can override its own amount with StartingAmount.
 */
UCLASS(Config = Game)
class HERORTS_API AResourceNode : public AActor
{
	GENERATED_BODY()

public:
	AResourceNode();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostInitializeComponents() override;

	UFUNCTION(BlueprintPure, Category = "Resources")
	EHeroResource GetResourceType() const { return ResourceType; }

	UFUNCTION(BlueprintPure, Category = "Resources")
	int32 GetRemaining() const { return Remaining; }

	UFUNCTION(BlueprintPure, Category = "Resources")
	bool IsDepleted() const { return Remaining <= 0; }

	/** Server only. Takes up to Requested from the node and returns what was taken. Destroys the node when empty. */
	int32 Harvest(int32 Requested);

	/** Sets the type before the node is spawned into play (spawners and tests). */
	void SetResourceType(EHeroResource NewType) { ResourceType = NewType; }

	/** Server only. Sets the amount left, for spawners and tests. */
	void SetRemaining(int32 NewRemaining);

	/** Nearest node of a type that still has resources, or any type when bAnyType. Null if none within MaxDistance. */
	static AResourceNode* FindNearest(const UWorld* World, const FVector& From, EHeroResource Type, bool bAnyType, float MaxDistance);

protected:
	UPROPERTY(VisibleAnywhere, Category = "Resources")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(EditAnywhere, Category = "Resources")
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
