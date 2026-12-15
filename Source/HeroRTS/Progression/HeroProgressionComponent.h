#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Game/HeroRTSTypes.h"
#include "HeroProgressionComponent.generated.h"

class AHeroRTSPlayerState;
class UHeroProgressionComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnHeroXPChanged, UHeroProgressionComponent*);

/**
 * Hero XP and the faction age purchase for one player. Lives on the player's AHeroRTSPlayerState
 * (the game mode adds it), and drives AHeroRTSPlayerState::SetHeroLevel and SetFactionAge.
 *
 * XP is replicated for the HUD. Only the server changes anything; a client asks for Age 2 through
 * ServerRequestAdvanceAge, which works because the player state is owned by the player's controller.
 */
UCLASS(ClassGroup = (HeroRTS), meta = (BlueprintSpawnableComponent))
class HERORTS_API UHeroProgressionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHeroProgressionComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The component on this player state, if any. */
	static UHeroProgressionComponent* Find(const AActor* PlayerState);

	/** Server only. Returns the existing component or adds one. */
	static UHeroProgressionComponent* FindOrAdd(AHeroRTSPlayerState* PlayerState);

	UFUNCTION(BlueprintPure, Category = "Progression")
	int32 GetXP() const { return XP; }

	/** Total XP the next level needs, or INDEX_NONE at max level. */
	UFUNCTION(BlueprintPure, Category = "Progression")
	int32 GetXPForNextLevel() const;

	/** Server only. Adds XP and raises the hero level when a threshold is crossed. */
	void AddXP(int32 Amount);

	/** The price of the next age, or zero if there is none to buy. */
	UFUNCTION(BlueprintPure, Category = "Progression")
	FResourceAmount GetNextAgeCost() const;

	UFUNCTION(BlueprintPure, Category = "Progression")
	bool CanAdvanceAge() const;

	/** Server only. Spends the next age's cost and advances the faction age. */
	bool TryAdvanceAge();

	/** Owning client: ask the server to buy the next age (for the command view UI or HUD). */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Progression")
	void ServerRequestAdvanceAge();

	FOnHeroXPChanged OnXPChanged;

protected:
	UPROPERTY(ReplicatedUsing = OnRep_XP, BlueprintReadOnly, Category = "Progression")
	int32 XP = 0;

	UFUNCTION()
	void OnRep_XP() { OnXPChanged.Broadcast(this); }

	AHeroRTSPlayerState* GetHeroPlayerState() const;
	bool HasAuthority() const;
};
