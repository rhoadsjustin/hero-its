#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Game/HeroRTSTypes.h"
#include "HeroPlayerController.generated.h"

class ACommandViewCamera;
class UArmyCommandComponent;
class AHeroCharacter;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

/**
 * One controller for both views. The hero stays possessed the whole time; command view only
 * changes the camera (a local ACommandViewCamera) and which input mapping context is active.
 *
 * Server-authoritative flow for the toggle:
 *   1. The local player presses Toggle View.
 *   2. ServerRequestViewMode runs on the server and asks AHeroRTSGameMode::CanChangeViewMode.
 *   3. If allowed, the server writes AHeroRTSPlayerState::ViewMode (replicated).
 *   4. The owning client gets OnRep_ViewMode -> ApplyViewMode, which swaps camera and input.
 *      In single-player (listen server) steps 2-4 run locally in the same frame.
 *
 * Input actions and mapping contexts are built in code with default bindings, so the project
 * works without any binary .uasset files. They can be moved to editor assets later.
 */
UCLASS(Config = Game)
class HERORTS_API AHeroPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AHeroPlayerController();

	virtual void PlayerTick(float DeltaTime) override;

	/** Local only. Swaps camera, cursor and input to match the server's view mode. */
	void ApplyViewMode(EHeroViewMode NewMode);

	/** The view mode as the server last reported it. */
	UFUNCTION(BlueprintPure, Category = "View Mode")
	EHeroViewMode GetViewMode() const;

	UFUNCTION(BlueprintPure, Category = "View Mode")
	bool IsInCommandView() const { return GetViewMode() == EHeroViewMode::Command; }

	UArmyCommandComponent* GetArmyCommand() const { return ArmyCommand; }

	/** Local: whether the pause / end-of-match menu keys are active. */
	bool IsMenuActive() const { return bMenuContextActive; }

	/** Pause or resume the match (server decides; single-player only for now). */
	UFUNCTION(Server, Reliable)
	void ServerRequestPause(bool bPause);

	/** Restart the match (server decides: after the match ends, or any time in single-player). */
	UFUNCTION(Server, Reliable)
	void ServerRequestRestart();
	/** Local: true while the left button is held for a box select that has moved far enough. */
	bool GetSelectionBox(FVector2D& OutCornerA, FVector2D& OutCornerB) const;

	/**
	 * Local: true when the last real input came from a gamepad (a button, or a stick or trigger
	 * pushed past a small dead zone); false after a key press, mouse click or mouse move.
	 * In command view a pad hides the mouse cursor and uses the screen-centre reticle instead.
	 */
	bool IsUsingGamepad() const { return bUsingGamepad; }

	/**
	 * Command view cursor, shared by selection, orders and building placement: the mouse with a
	 * mouse, the centre of the screen (a ray along the camera) with a pad.
	 */
	bool GetCommandCursorHit(FHitResult& OutHit) const;

	/** Local: true while A is held on a pad in command view, painting a selection. */
	bool IsPaintSelecting() const { return bPaintSelecting; }

	/** Ground radius, in cm, that a held A paints at the current zoom. */
	float GetPaintSelectRadius() const;

	ACommandViewCamera* GetCommandCamera() const { return CommandCamera; }

	/** Command view: moves the camera to the hero, or to this player's town hall. False if there is none. */
	bool JumpCameraToHero();
	bool JumpCameraToTownHall();

	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

	/**
	 * Pad aim assist for X: the live enemy pawn nearest Point within Radius (2D), or null.
	 * A moving soldier is hard to keep under a centre reticle, so an order that lands on the
	 * ground next to one attacks it instead.
	 */
	static AActor* FindPadOrderSnap(UWorld* World, uint8 MyTeam, const FVector& Point, float Radius);

	/** True when an input event should switch the device mode to gamepad (true) or mouse/keyboard (false); unset when it says nothing. */
	static TOptional<bool> ClassifyInputDevice(const FKey& Key, EInputEvent Event, float Amount);

protected:
	virtual void SetupInputComponent() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// --- Server RPCs ---

	UFUNCTION(Server, Reliable)
	void ServerRequestViewMode(EHeroViewMode NewMode);

	// --- Input handlers ---

	void OnToggleView(const FInputActionValue& Value);
	void OnMove(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void OnJumpStarted(const FInputActionValue& Value);
	void OnJumpCompleted(const FInputActionValue& Value);
	void OnCommandPan(const FInputActionValue& Value);
	void OnCommandZoomStep(const FInputActionValue& Value);
	void OnCommandZoomAxis(const FInputActionValue& Value);
	void OnCommandRotate(const FInputActionValue& Value);
	void OnMenu(const FInputActionValue& Value);
	void OnRestart(const FInputActionValue& Value);

	/** Adds the menu keys while paused or after the match, and takes them away otherwise. */
	void UpdateMenuContext();

	void OnCommandSelect(const FInputActionValue& Value);
	void OnCommandSelectReleased(const FInputActionValue& Value);
	void OnCommandSelectArmy(const FInputActionValue& Value);
	void OnCommandSelectIdleWorkers(const FInputActionValue& Value);
	void OnCommandOrder(const FInputActionValue& Value);
	void OnCommandClearSelection(const FInputActionValue& Value);
	void OnCommandSelectOnScreen(const FInputActionValue& Value);
	void OnCommandJumpToHero(const FInputActionValue& Value);
	void OnCommandJumpToTownHall(const FInputActionValue& Value);

	/** Switches between pad and mouse cursor handling; shows or hides the mouse in command view. */
	void SetUsingGamepad(bool bGamepad);

	/** While A is held on a pad: adds everything of ours near the reticle to the selection. */
	void TickPaintSelect();

	/** Builds the default actions and contexts once. */
	void BuildDefaultInput();

	ACommandViewCamera* GetOrSpawnCommandCamera();

	AHeroCharacter* GetHero() const;

	// --- Input objects (created at runtime) ---

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> GlobalContext;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> ThirdPersonContext;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> CommandContext;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> MenuContext;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MenuAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> RestartAction;

	UPROPERTY(Transient) TObjectPtr<UInputAction> ToggleViewAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LookAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> JumpAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CommandPanAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CommandZoomStepAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CommandZoomAxisAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CommandRotateAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CommandSelectAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CommandOrderAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CommandSelectArmyAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CommandSelectIdleWorkersAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CommandClearSelectionAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CommandSelectOnScreenAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CommandJumpToHeroAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> CommandJumpToTownHallAction;

	/** Army selection and orders from command view. */
	UPROPERTY(VisibleAnywhere, Category = "Army")
	TObjectPtr<UArmyCommandComponent> ArmyCommand;

	// --- Command view state (local) ---

	UPROPERTY(Transient)
	TObjectPtr<ACommandViewCamera> CommandCamera;

	/** The mode this client is currently showing. */
	EHeroViewMode AppliedViewMode = EHeroViewMode::ThirdPerson;

	FVector2D PendingPan = FVector2D::ZeroVector;

	bool bMenuContextActive = false;
	/** Mouse position when the select button went down; valid while bSelectHeld. */
	FVector2D SelectPressPosition = FVector2D::ZeroVector;
	bool bSelectHeld = false;
	bool bUsingGamepad = false;
	bool bPaintSelecting = false;
	float PendingZoomAxis = 0.f;
	float PendingRotate = 0.f;

	// --- Tuning. GUESS: all first-pass values. ---

	UPROPERTY(Config, EditDefaultsOnly, Category = "View Mode")
	float ViewBlendTime = 0.35f;

	/** Pan speed in cm/s when fully zoomed in; scales up to 3x when fully zoomed out. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Command View")
	float PanSpeed = 2000.f;

	/** Share of the screen edge that pans the camera when the mouse rests there. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Command View")
	float EdgePanMargin = 0.02f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Command View")
	bool bEdgePanEnabled = true;

	/** Arm length change per mouse wheel notch, in cm. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Command View")
	float ZoomStep = 300.f;

	/** Arm length change per second for analogue zoom (gamepad triggers), in cm. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Command View")
	float ZoomAxisSpeed = 2500.f;

	/** Degrees per second when rotating with Q/E or the right stick. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Command View")
	float RotateSpeed = 90.f;

	/** Pixels the mouse must move with the left button down before a click becomes a box select. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Command View")
	float BoxSelectThreshold = 12.f;

	/** Gamepad: ground radius, in cm, that holding A paints, fully zoomed in and fully zoomed out. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Command View")
	float PaintSelectRadiusNear = 250.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Command View")
	float PaintSelectRadiusFar = 900.f;
};
