#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Gear/HeroGear.h"
#include "GearCache.generated.h"

class AGearGuard;
class AHeroCharacter;
class UStaticMeshComponent;

/**
 * A guarded chest with one piece of gear. While any guard lives the chest is shut and nobody
 * knows what is inside. When the last one falls the gear appears over the chest, and the first
 * living hero to walk up to it puts it on. No button, so it works the same on a pad.
 */
UCLASS(NotPlaceable)
class HERORTS_API AGearCache : public AActor
{
	GENERATED_BODY()

public:
	AGearCache();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	/** Server only. Sets what is inside and posts the guards around the chest (none: it opens at once). */
	void Setup(EHeroGear InGear, bool bHard, bool bGuarded = true);

	/** Server only. Opens the chest if its guards are gone and hands the gear to a hero in reach. */
	void CheckPickup();

	bool IsOpen() const { return bOpen; }

	/** Only meaningful once the chest is open. */
	EHeroGear GetGear() const { return Gear; }

	int32 GetLivingGuards() const;

	/** Server only. */
	const TArray<TObjectPtr<AGearGuard>>& GetGuards() const { return Guards; }

	/**
	 * Server: puts a chest on every map actor tagged GearSpot (at most one per kind of gear; hard
	 * and home spots are filled first), or on the fallback spots around Origin when the map has none. Forward points
	 * at the enemy base. Returns how many were placed.
	 */
	static int32 SpawnAll(UWorld* World, const FVector& Origin, const FVector& Forward, FRandomStream& Random);

protected:
	virtual void BeginPlay() override;

	/** The hero that gets the gear: the nearest living one in reach that doesn't have it. */
	AHeroCharacter* FindTaker() const;

	void UpdateLook();

	UFUNCTION()
	void OnRep_Open() { UpdateLook(); }

	UPROPERTY(VisibleAnywhere, Category = "Gear")
	TObjectPtr<UStaticMeshComponent> Chest;

	/** The gear floating over the open chest. */
	UPROPERTY(VisibleAnywhere, Category = "Gear")
	TObjectPtr<UStaticMeshComponent> Item;

	/** Set with bOpen, so clients can't look inside early. */
	UPROPERTY(ReplicatedUsing = OnRep_Open)
	EHeroGear Gear = EHeroGear::Count;

	UPROPERTY(ReplicatedUsing = OnRep_Open)
	bool bOpen = false;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AGearGuard>> Guards;

private:
	/** Server: what is inside before the chest opens. */
	EHeroGear HiddenGear = EHeroGear::Count;
	FTimerHandle CheckTimer;
};
