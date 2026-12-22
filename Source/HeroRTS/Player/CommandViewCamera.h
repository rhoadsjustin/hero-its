#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CommandViewCamera.generated.h"

class UCameraComponent;
class USpringArmComponent;

/**
 * The top-down camera rig used in command view. It is purely local and cosmetic:
 * spawned on the owning client only, never replicated, and it has no say over game rules.
 * Anything it decides (an order, a building spot) is sent to the server through the controller.
 *
 * The rig's root sits on the ground at the focus point; the spring arm pitches down and
 * its length is the zoom.
 */
UCLASS(NotPlaceable)
class HERORTS_API ACommandViewCamera : public AActor
{
	GENERATED_BODY()

public:
	ACommandViewCamera();

	/** Moves the focus point. Direction is in camera space: X = right, Y = forward. */
	void Pan(const FVector2D& Direction, float Distance);

	/** Positive values move closer to the ground. */
	void Zoom(float Delta);

	/** Turns the rig around its focus point, in degrees. */
	void Rotate(float DeltaYaw);

	/** Places the rig over a point (for example the hero) facing a yaw. */
	void FocusOn(const FVector& GroundLocation, float Yaw);

	/** Moves the focus point to a spot, keeping the current yaw and zoom (jump to hero / base). */
	void MoveFocusTo(const FVector& GroundLocation);

	/** 0 when fully zoomed in, 1 when fully zoomed out. Used to scale pan speed. */
	float GetZoomAlpha() const;

	UCameraComponent* GetCamera() const { return Camera; }

protected:
	UPROPERTY(VisibleAnywhere, Category = "Command View")
	TObjectPtr<USceneComponent> Focus;

	UPROPERTY(VisibleAnywhere, Category = "Command View")
	TObjectPtr<USpringArmComponent> Arm;

	UPROPERTY(VisibleAnywhere, Category = "Command View")
	TObjectPtr<UCameraComponent> Camera;

	// GUESS: all numbers below are first-pass values to tune in play.

	/** Downward pitch of the camera, in degrees (negative looks down). */
	UPROPERTY(EditDefaultsOnly, Category = "Command View")
	float Pitch = -60.f;

	UPROPERTY(EditDefaultsOnly, Category = "Command View")
	float MinArmLength = 800.f;

	UPROPERTY(EditDefaultsOnly, Category = "Command View")
	float MaxArmLength = 5000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Command View")
	float StartArmLength = 2200.f;
};
