#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Buildings/BuildingPlacementRules.h"
#include "BuildingPlacementComponent.generated.h"

class ABuildingGhost;
class AHeroBarracks;
class AHeroBuilding;
class AHeroRTSPlayerState;
class AHeroTownHall;
class APlayerController;
class UEnhancedInputComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

/**
 * Lives on each player's controller (added by UBuildingsWorldSubsystem, so Player/ needs no edits).
 *
 * Command view only. Keyboard and mouse:
 *   1 / 2 / 3  start placing a town hall / barracks / tower (BuildableClasses order)
 *   mouse      moves the ghost, snapped to the grid; green = ok, red = not
 *   R          rotate 90 degrees
 *   left click place (the server checks again and pays with TrySpend)
 *   right click or Esc cancel
 *   T          train one unit at the barracks under the cursor, or your first barracks
 *              (over your town hall: train a worker instead)
 *   V          train one worker at your town hall
 *   U          advance to the next age (Age 2), if you can afford it
 * GUESS (gamepad): D-pad up cycles buildings, A places, B cancels, right shoulder rotates,
 * Y trains a unit, D-pad down trains a worker, D-pad right advances the age.
 * The ghost follows the screen centre when there is no mouse.
 *
 * While placing, its input context sits above the controller's command context, so left and
 * right click go to placement and not to select and order.
 */
UCLASS(ClassGroup = (HeroRTS))
class HERORTS_API UBuildingPlacementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBuildingPlacementComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Local. Starts placing BuildableClasses[Index]. */
	void BeginPlacement(int32 Index);
	void CancelPlacement();
	void ConfirmPlacement();
	void RotateGhost();

	bool IsPlacing() const { return PlacingIndex != INDEX_NONE; }

	/** Which BuildableClasses entry the ghost is showing, or INDEX_NONE. */
	int32 GetPlacingIndex() const { return PlacingIndex; }

	TSubclassOf<AHeroBuilding> GetBuildableClass(int32 Index) const;

	/** The result of the last local check, for a HUD hint. */
	EBuildingPlaceResult GetPreviewResult() const { return PreviewResult; }

	/** Local. What T, V and U do, callable without a key press (UI buttons, the playtest bot). */
	void RequestTrainUnit();
	void RequestTrainWorker();
	void RequestAdvanceAge();

	/** Local. Asks the server to place BuildableClasses[Index] at a ground point: what a confirmed ghost sends. */
	void RequestPlaceAt(int32 Index, const FVector& GroundLocation, float Yaw) { ServerPlaceBuilding(Index, GroundLocation, Yaw); }

	/** Server. Places BuildableClasses[Index]; the same path ServerPlaceBuilding uses. */
	AHeroBuilding* PlaceOnServer(int32 Index, const FVector& GroundLocation, float Yaw, EBuildingPlaceResult& OutResult);

protected:
	UFUNCTION(Server, Reliable)
	void ServerPlaceBuilding(int32 Index, FVector_NetQuantize GroundLocation, float Yaw);

	UFUNCTION(Server, Reliable)
	void ServerQueueUnit(AHeroBarracks* Barracks);

	UFUNCTION(Server, Reliable)
	void ServerQueueWorker(AHeroTownHall* TownHall);

	UFUNCTION(Client, Reliable)
	void ClientPlacementRefused(EBuildingPlaceResult Result);

	APlayerController* GetPC() const;
	AHeroRTSPlayerState* GetHeroPlayerState() const;
	bool IsInCommandView() const;
	bool GetCursorGround(FHitResult& OutHit) const;

	void SetupLocalInput();
	void SetPlacingContextActive(bool bActive);

	void OnBuildSlot1(const FInputActionValue& Value) { BeginPlacement(0); }
	void OnBuildSlot2(const FInputActionValue& Value) { BeginPlacement(1); }
	void OnBuildSlot3(const FInputActionValue& Value) { BeginPlacement(2); }
	void OnBuildCycle(const FInputActionValue& Value);
	void OnConfirm(const FInputActionValue& Value) { ConfirmPlacement(); }
	void OnCancel(const FInputActionValue& Value) { CancelPlacement(); }
	void OnRotate(const FInputActionValue& Value) { RotateGhost(); }
	void OnTrain(const FInputActionValue& Value);
	void OnTrainWorker(const FInputActionValue& Value);
	void OnAdvanceAge(const FInputActionValue& Value);

	/** The player's own standing town hall: the one under the cursor if any, else the first found. */
	AHeroTownHall* FindMyTownHall(bool bUnderCursorOnly) const;

	UPROPERTY(Transient) TObjectPtr<UEnhancedInputComponent> PlacementInput;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> HotkeyContext;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> PlacingContext;
	UPROPERTY(Transient) TObjectPtr<UInputAction> BuildSlot1Action;
	UPROPERTY(Transient) TObjectPtr<UInputAction> BuildSlot2Action;
	UPROPERTY(Transient) TObjectPtr<UInputAction> BuildSlot3Action;
	UPROPERTY(Transient) TObjectPtr<UInputAction> BuildCycleAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ConfirmAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CancelAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> RotateAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TrainAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TrainWorkerAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> AdvanceAgeAction;

	UPROPERTY(Transient)
	TObjectPtr<ABuildingGhost> Ghost;

	int32 PlacingIndex = INDEX_NONE;
	float GhostYaw = 0.f;
	FVector LastCursorGround = FVector::ZeroVector;
	EBuildingPlaceResult PreviewResult = EBuildingPlaceResult::NotAllowed;
	bool bPlacingContextActive = false;
};
