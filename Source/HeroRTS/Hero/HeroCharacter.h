#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "HeroCharacter.generated.h"

class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;

/**
 * The player's hero, played in third person. Follows the UE5 third-person template layout
 * (spring arm + follow camera, rotate toward movement). Input is routed in by
 * AHeroPlayerController, which owns the switch between this view and command view.
 *
 * Movement replicates through UCharacterMovementComponent's built-in client prediction
 * and server correction, so it is already server-authoritative.
 */
UCLASS(Config = Game)
class HERORTS_API AHeroCharacter : public ACharacter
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

protected:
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
};
