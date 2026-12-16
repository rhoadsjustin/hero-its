#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HeroCharacterArtComponent.generated.h"

class UAnimSequence;
class UMeshComponent;
class UPrimitiveComponent;
class USceneComponent;
class USkeletalMesh;
class USkeletalMeshComponent;

/** One-shot animations an owner can ask for. */
UENUM(BlueprintType)
enum class EHeroArtAction : uint8
{
	Attack,
	Bash,
	WarCry
};

/** A character's skinned mesh and its animations. Any animation may be left empty. */
USTRUCT(BlueprintType)
struct HERORTS_API FHeroCharacterArtSet
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TSoftObjectPtr<USkeletalMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TSoftObjectPtr<UAnimSequence> Idle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TSoftObjectPtr<UAnimSequence> Walk;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TSoftObjectPtr<UAnimSequence> Attack;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TSoftObjectPtr<UAnimSequence> Bash;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TSoftObjectPtr<UAnimSequence> WarCry;

	/** Looped while the owner works in place (workers gathering). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TSoftObjectPtr<UAnimSequence> Work;

	/** Played once; the last frame holds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	TSoftObjectPtr<UAnimSequence> Death;

	/** The art set for one of the project's characters, by name: Warlord, Soldier or Worker. */
	static FHeroCharacterArtSet ForCharacter(const TCHAR* Name);
};

/**
 * Puts a skinned model on an ACharacter in place of its placeholder shapes, and picks its
 * animation each frame: a one-shot action, else walk while moving, else work, else idle.
 * Purely cosmetic and local: nothing here is replicated or affects the game rules.
 * With no art assets found, it does nothing and the placeholders stay.
 */
UCLASS(ClassGroup = (HeroRTS), meta = (BlueprintSpawnableComponent))
class HERORTS_API UHeroCharacterArtComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHeroCharacterArtComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	FHeroCharacterArtSet Art;

	/** Yaw of the model relative to the capsule. The models face +Y, so -90 makes them face +X. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art")
	float MeshYaw = -90.f;

	/** Ground speed (cm/s) at which Walk plays at its authored rate. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Art", meta = (ClampMin = "1"))
	float WalkAnimSpeed = 260.f;

	/** A placeholder shape to hide once the model is on. Call from the owner's constructor. */
	void AddPlaceholder(UPrimitiveComponent* Placeholder);

	/** Loads the model onto the owner's mesh. Safe to call more than once; false if no art. */
	bool ApplyArt();

	bool IsArtApplied() const { return bApplied; }

	/**
	 * Attaches Component to Bone so that a mesh modeled around that bone's rest position (as the
	 * Warlord's weapons are) sits in the hand. False if the art or the bone is missing.
	 */
	bool AttachToBone(USceneComponent* Component, FName Bone);

	void PlayAction(EHeroArtAction Action);
	void SetWorking(bool bInWorking) { bWorking = bInWorking; }
	void SetDead(bool bInDead) { bDead = bInDead; }

	/** Tints every "Team" material slot on the model and on components attached to it. */
	void SetTeamColor(const FLinearColor& Color);

	/** The colour used for a team until factions have art. Index = team id. GUESS. */
	static FLinearColor TeamColor(uint8 TeamId);

	/** Applies TeamColor to the "Team" slots of one mesh. Used by buildings too. */
	static void ApplyTeamColor(UMeshComponent* Mesh, const FLinearColor& Color);

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	USkeletalMeshComponent* GetOwnerMesh() const;
	UAnimSequence* PickAnimation(bool& bOutLoop, float& OutRate);
	void RefreshTeamColor();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPrimitiveComponent>> Placeholders;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> CurrentAnim;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> ActionAnim;

	float ActionTimeLeft = 0.f;
	bool bApplied = false;
	bool bWorking = false;
	bool bDead = false;
	uint8 LastTeam = 254;
	FLinearColor TeamTint = FLinearColor::White;
	bool bHasTeamTint = false;
};
