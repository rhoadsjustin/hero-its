#include "Player/HeroPlayerController.h"

#include "Game/HeroRTSGameMode.h"
#include "Game/HeroRTSPlayerState.h"
#include "DrawDebugHelpers.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Hero/HeroCharacter.h"
#include "HeroRTS.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Player/CommandViewCamera.h"
#include "Game/HeroRTSGameState.h"
#include "Units/ArmyCommandComponent.h"

namespace HeroInput
{
	UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(Outer, FName(Name));
		Action->ValueType = Type;
		return Action;
	}

	UInputModifierNegate* Negate(UObject* Outer, bool bX = true, bool bY = true, bool bZ = true)
	{
		UInputModifierNegate* Mod = NewObject<UInputModifierNegate>(Outer);
		Mod->bX = bX;
		Mod->bY = bY;
		Mod->bZ = bZ;
		return Mod;
	}

	UInputModifierSwizzleAxis* SwizzleYXZ(UObject* Outer)
	{
		UInputModifierSwizzleAxis* Mod = NewObject<UInputModifierSwizzleAxis>(Outer);
		Mod->Order = EInputAxisSwizzle::YXZ;
		return Mod;
	}

	/** Maps W/A/S/D onto a 2D axis: X = right, Y = forward. */
	void MapWASD(UObject* Outer, UInputMappingContext* Context, const UInputAction* Action)
	{
		Context->MapKey(Action, EKeys::D);
		Context->MapKey(Action, EKeys::A).Modifiers.Add(Negate(Outer));
		Context->MapKey(Action, EKeys::W).Modifiers.Add(SwizzleYXZ(Outer));
		FEnhancedActionKeyMapping& Back = Context->MapKey(Action, EKeys::S);
		Back.Modifiers.Add(SwizzleYXZ(Outer));
		Back.Modifiers.Add(Negate(Outer));
	}
}

AHeroPlayerController::AHeroPlayerController()
{
	bShowMouseCursor = false;
	bEnableClickEvents = false;
	DefaultMouseCursor = EMouseCursor::Default;

	ArmyCommand = CreateDefaultSubobject<UArmyCommandComponent>(TEXT("ArmyCommand"));
}

AHeroCharacter* AHeroPlayerController::GetHero() const
{
	return GetPawn<AHeroCharacter>();
}

EHeroViewMode AHeroPlayerController::GetViewMode() const
{
	if (const AHeroRTSPlayerState* PS = GetPlayerState<AHeroRTSPlayerState>())
	{
		return PS->GetViewMode();
	}
	return EHeroViewMode::ThirdPerson;
}

// ---------------------------------------------------------------------------------------------
// Input setup
// ---------------------------------------------------------------------------------------------

void AHeroPlayerController::BuildDefaultInput()
{
	using namespace HeroInput;

	if (GlobalContext)
	{
		return;
	}

	ToggleViewAction      = MakeAction(this, TEXT("IA_ToggleView"), EInputActionValueType::Boolean);
	MoveAction            = MakeAction(this, TEXT("IA_Move"), EInputActionValueType::Axis2D);
	LookAction            = MakeAction(this, TEXT("IA_Look"), EInputActionValueType::Axis2D);
	JumpAction            = MakeAction(this, TEXT("IA_Jump"), EInputActionValueType::Boolean);
	CommandPanAction      = MakeAction(this, TEXT("IA_CommandPan"), EInputActionValueType::Axis2D);
	CommandZoomStepAction = MakeAction(this, TEXT("IA_CommandZoomStep"), EInputActionValueType::Axis1D);
	CommandZoomAxisAction = MakeAction(this, TEXT("IA_CommandZoomAxis"), EInputActionValueType::Axis1D);
	CommandRotateAction   = MakeAction(this, TEXT("IA_CommandRotate"), EInputActionValueType::Axis1D);
	CommandSelectAction   = MakeAction(this, TEXT("IA_CommandSelect"), EInputActionValueType::Boolean);
	CommandOrderAction    = MakeAction(this, TEXT("IA_CommandOrder"), EInputActionValueType::Boolean);
	CommandSelectArmyAction = MakeAction(this, TEXT("IA_CommandSelectArmy"), EInputActionValueType::Boolean);
	CommandSelectIdleWorkersAction = MakeAction(this, TEXT("IA_CommandSelectIdleWorkers"), EInputActionValueType::Boolean);

	MenuAction    = MakeAction(this, TEXT("IA_Menu"), EInputActionValueType::Boolean);
	RestartAction = MakeAction(this, TEXT("IA_Restart"), EInputActionValueType::Boolean);
	// Both must work while the game is paused.
	MenuAction->bTriggerWhenPaused = true;
	RestartAction->bTriggerWhenPaused = true;

	// Always active: the toggle itself.
	// GUESS: Tab on keyboard, the View button (left "special" button) on an Xbox pad.
	GlobalContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Global"));
	GlobalContext->MapKey(ToggleViewAction, EKeys::Tab);
	GlobalContext->MapKey(ToggleViewAction, EKeys::Gamepad_Special_Left);
	// Pause / resume. Escape cancels a building ghost first (the placing context outranks this).
	// GUESS: Esc or P on keyboard, Start (Menu button) on an Xbox pad.
	GlobalContext->MapKey(MenuAction, EKeys::Escape);
	GlobalContext->MapKey(MenuAction, EKeys::P);
	GlobalContext->MapKey(MenuAction, EKeys::Gamepad_Special_Right);

	// Only while paused or after the match: Enter or A restarts. Outranks every other context,
	// so A doesn't also jump or select underneath the menu.
	MenuContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Menu"));
	MenuContext->MapKey(RestartAction, EKeys::Enter);
	MenuContext->MapKey(RestartAction, EKeys::Gamepad_FaceButton_Bottom);

	// Third person: same bindings as the UE5 third-person template.
	ThirdPersonContext = NewObject<UInputMappingContext>(this, TEXT("IMC_ThirdPerson"));
	MapWASD(this, ThirdPersonContext, MoveAction);
	ThirdPersonContext->MapKey(MoveAction, EKeys::Gamepad_Left2D);
	ThirdPersonContext->MapKey(LookAction, EKeys::Mouse2D).Modifiers.Add(Negate(this, false, true, false));
	ThirdPersonContext->MapKey(LookAction, EKeys::Gamepad_Right2D).Modifiers.Add(Negate(this, false, true, false));
	ThirdPersonContext->MapKey(JumpAction, EKeys::SpaceBar);
	ThirdPersonContext->MapKey(JumpAction, EKeys::Gamepad_FaceButton_Bottom);

	// Command view.
	// Keyboard and mouse: WASD or screen edge to pan, wheel to zoom, Q/E to rotate,
	// left click to select, right click to order.
	// GUESS (gamepad, an open question in the handoff): left stick pans, right stick X rotates,
	// triggers zoom, A selects and X orders at the screen centre.
	CommandContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Command"));
	MapWASD(this, CommandContext, CommandPanAction);
	CommandContext->MapKey(CommandPanAction, EKeys::Gamepad_Left2D);
	CommandContext->MapKey(CommandZoomStepAction, EKeys::MouseWheelAxis);
	CommandContext->MapKey(CommandZoomAxisAction, EKeys::Gamepad_RightTriggerAxis);
	CommandContext->MapKey(CommandZoomAxisAction, EKeys::Gamepad_LeftTriggerAxis).Modifiers.Add(Negate(this));
	CommandContext->MapKey(CommandRotateAction, EKeys::E);
	CommandContext->MapKey(CommandRotateAction, EKeys::Q).Modifiers.Add(Negate(this));
	CommandContext->MapKey(CommandRotateAction, EKeys::Gamepad_RightX);
	CommandContext->MapKey(CommandSelectAction, EKeys::LeftMouseButton);
	CommandContext->MapKey(CommandSelectAction, EKeys::Gamepad_FaceButton_Bottom);
	CommandContext->MapKey(CommandOrderAction, EKeys::RightMouseButton);
	CommandContext->MapKey(CommandOrderAction, EKeys::Gamepad_FaceButton_Left);
	// GUESS: Z / LB selects the whole army, X / D-pad left the idle workers. Both work on a pad,
	// where there is no box select.
	CommandContext->MapKey(CommandSelectArmyAction, EKeys::Z);
	CommandContext->MapKey(CommandSelectArmyAction, EKeys::Gamepad_LeftShoulder);
	CommandContext->MapKey(CommandSelectIdleWorkersAction, EKeys::X);
	CommandContext->MapKey(CommandSelectIdleWorkersAction, EKeys::Gamepad_DPad_Left);
}

void AHeroPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	BuildDefaultInput();

	if (IsLocalPlayerController())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(GlobalContext, 1);
			Subsystem->AddMappingContext(ThirdPersonContext, 0);
		}
	}

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
	if (!Input)
	{
		UE_LOG(LogHeroRTS, Error, TEXT("%s needs Enhanced Input. Check Config/DefaultInput.ini."), *GetName());
		return;
	}

	Input->BindAction(ToggleViewAction, ETriggerEvent::Started, this, &ThisClass::OnToggleView);
	Input->BindAction(MenuAction, ETriggerEvent::Started, this, &ThisClass::OnMenu);
	Input->BindAction(RestartAction, ETriggerEvent::Started, this, &ThisClass::OnRestart);

	Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ThisClass::OnMove);
	Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &ThisClass::OnLook);
	Input->BindAction(JumpAction, ETriggerEvent::Started, this, &ThisClass::OnJumpStarted);
	Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &ThisClass::OnJumpCompleted);

	Input->BindAction(CommandPanAction, ETriggerEvent::Triggered, this, &ThisClass::OnCommandPan);
	Input->BindAction(CommandZoomStepAction, ETriggerEvent::Triggered, this, &ThisClass::OnCommandZoomStep);
	Input->BindAction(CommandZoomAxisAction, ETriggerEvent::Triggered, this, &ThisClass::OnCommandZoomAxis);
	Input->BindAction(CommandRotateAction, ETriggerEvent::Triggered, this, &ThisClass::OnCommandRotate);
	Input->BindAction(CommandSelectAction, ETriggerEvent::Started, this, &ThisClass::OnCommandSelect);
	Input->BindAction(CommandSelectAction, ETriggerEvent::Completed, this, &ThisClass::OnCommandSelectReleased);
	Input->BindAction(CommandSelectArmyAction, ETriggerEvent::Started, this, &ThisClass::OnCommandSelectArmy);
	Input->BindAction(CommandSelectIdleWorkersAction, ETriggerEvent::Started, this, &ThisClass::OnCommandSelectIdleWorkers);
	Input->BindAction(CommandOrderAction, ETriggerEvent::Started, this, &ThisClass::OnCommandOrder);
}

// ---------------------------------------------------------------------------------------------
// View mode
// ---------------------------------------------------------------------------------------------

void AHeroPlayerController::OnToggleView(const FInputActionValue& Value)
{
	const EHeroViewMode Next = IsInCommandView() ? EHeroViewMode::ThirdPerson : EHeroViewMode::Command;
	ServerRequestViewMode(Next);
}

void AHeroPlayerController::ServerRequestViewMode_Implementation(EHeroViewMode NewMode)
{
	AHeroRTSGameMode* GameMode = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>();
	AHeroRTSPlayerState* PS = GetPlayerState<AHeroRTSPlayerState>();
	if (!GameMode || !PS || PS->GetViewMode() == NewMode)
	{
		return;
	}

	if (!GameMode->CanChangeViewMode(this, NewMode))
	{
		return;
	}

	PS->SetViewMode(NewMode);
	GameMode->OnViewModeChanged(this, NewMode);
}

void AHeroPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	// GUESS: a fresh hero (first spawn or respawn) always starts in third person, because
	// possessing a pawn resets the camera to it. Respawn rules are still open in the handoff.
	if (AHeroRTSPlayerState* PS = GetPlayerState<AHeroRTSPlayerState>())
	{
		PS->SetViewMode(EHeroViewMode::ThirdPerson);
	}
}

void AHeroPlayerController::ApplyViewMode(EHeroViewMode NewMode)
{
	if (!IsLocalController() || NewMode == AppliedViewMode)
	{
		return;
	}
	AppliedViewMode = NewMode;

	UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());

	PendingPan = FVector2D::ZeroVector;
	PendingZoomAxis = 0.f;
	PendingRotate = 0.f;
	bSelectHeld = false;

	if (NewMode == EHeroViewMode::Command)
	{
		if (AHeroCharacter* Hero = GetHero())
		{
			Hero->StopJumping();
			Hero->SetCombatInputActive(false);
		}

		ACommandViewCamera* Camera = GetOrSpawnCommandCamera();
		if (const APawn* Hero = GetPawn())
		{
			// Start over the hero, facing the way the third-person camera faced.
			const FVector Feet = Hero->GetActorLocation() - FVector(0.f, 0.f, Hero->GetSimpleCollisionHalfHeight());
			Camera->FocusOn(Feet, GetControlRotation().Yaw);
		}
		SetViewTargetWithBlend(Camera, ViewBlendTime, VTBlend_EaseInOut, 2.f);

		if (Subsystem)
		{
			Subsystem->RemoveMappingContext(ThirdPersonContext);
			Subsystem->AddMappingContext(CommandContext, 0);
		}

		bShowMouseCursor = true;
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockInFullscreen);
		SetInputMode(InputMode);
	}
	else
	{
		if (APawn* Hero = GetPawn())
		{
			SetViewTargetWithBlend(Hero, ViewBlendTime, VTBlend_EaseInOut, 2.f);
		}
		if (AHeroCharacter* Hero = GetHero())
		{
			Hero->SetCombatInputActive(true);
		}

		if (Subsystem)
		{
			Subsystem->RemoveMappingContext(CommandContext);
			Subsystem->AddMappingContext(ThirdPersonContext, 0);
		}

		bShowMouseCursor = false;
		SetInputMode(FInputModeGameOnly());
	}
}

ACommandViewCamera* AHeroPlayerController::GetOrSpawnCommandCamera()
{
	if (!CommandCamera)
	{
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		CommandCamera = GetWorld()->SpawnActor<ACommandViewCamera>(ACommandViewCamera::StaticClass(), FTransform::Identity, Params);
	}
	return CommandCamera;
}

void AHeroPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (CommandCamera)
	{
		CommandCamera->Destroy();
		CommandCamera = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

// ---------------------------------------------------------------------------------------------
// Third-person handlers
// ---------------------------------------------------------------------------------------------

void AHeroPlayerController::OnMove(const FInputActionValue& Value)
{
	if (AHeroCharacter* Hero = GetHero())
	{
		Hero->MoveInput(Value.Get<FVector2D>());
	}
}

void AHeroPlayerController::OnLook(const FInputActionValue& Value)
{
	if (AHeroCharacter* Hero = GetHero())
	{
		Hero->LookInput(Value.Get<FVector2D>());
	}
}

void AHeroPlayerController::OnJumpStarted(const FInputActionValue& Value)
{
	if (AHeroCharacter* Hero = GetHero())
	{
		Hero->Jump();
	}
}

void AHeroPlayerController::OnJumpCompleted(const FInputActionValue& Value)
{
	if (AHeroCharacter* Hero = GetHero())
	{
		Hero->StopJumping();
	}
}

// ---------------------------------------------------------------------------------------------
// Command view handlers
// ---------------------------------------------------------------------------------------------

void AHeroPlayerController::OnCommandPan(const FInputActionValue& Value)
{
	PendingPan += Value.Get<FVector2D>();
}

void AHeroPlayerController::OnCommandZoomStep(const FInputActionValue& Value)
{
	if (CommandCamera)
	{
		CommandCamera->Zoom(Value.Get<float>() * ZoomStep);
	}
}

void AHeroPlayerController::OnCommandZoomAxis(const FInputActionValue& Value)
{
	PendingZoomAxis += Value.Get<float>();
}

void AHeroPlayerController::OnCommandRotate(const FInputActionValue& Value)
{
	PendingRotate += Value.Get<float>();
}

void AHeroPlayerController::OnCommandSelect(const FInputActionValue& Value)
{
	// With a mouse, wait for the release: a short click selects what is under the cursor, a
	// drag selects everything in the box. On a pad (no cursor) select at once.
	float MouseX = 0.f;
	float MouseY = 0.f;
	if (bShowMouseCursor && GetMousePosition(MouseX, MouseY))
	{
		SelectPressPosition = FVector2D(MouseX, MouseY);
		bSelectHeld = true;
		return;
	}

	FHitResult Hit;
	if (GetCommandCursorHit(Hit))
	{
		ArmyCommand->HandleSelectClick(Hit, false);
	}
}

bool AHeroPlayerController::GetSelectionBox(FVector2D& OutCornerA, FVector2D& OutCornerB) const
{
	float MouseX = 0.f;
	float MouseY = 0.f;
	if (!bSelectHeld || !IsInCommandView() || !GetMousePosition(MouseX, MouseY))
	{
		return false;
	}
	OutCornerA = SelectPressPosition;
	OutCornerB = FVector2D(MouseX, MouseY);
	return FVector2D::Distance(OutCornerA, OutCornerB) >= BoxSelectThreshold;
}

void AHeroPlayerController::OnCommandSelectReleased(const FInputActionValue& Value)
{
	if (!bSelectHeld)
	{
		return;
	}
	const bool bAdditive = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);

	FVector2D CornerA;
	FVector2D CornerB;
	if (GetSelectionBox(CornerA, CornerB))
	{
		bSelectHeld = false;
		ArmyCommand->SelectInScreenRect(CornerA, CornerB, bAdditive);
		return;
	}
	bSelectHeld = false;

	FHitResult Hit;
	if (!GetHitResultAtScreenPosition(SelectPressPosition, ECC_Visibility, false, Hit))
	{
		return;
	}
	ArmyCommand->HandleSelectClick(Hit, bAdditive);
	DrawDebugCircle(GetWorld(), Hit.ImpactPoint + FVector(0, 0, 5), 60.f, 24, FColor::Cyan,
		false, 0.75f, 0, 4.f, FVector::YAxisVector, FVector::XAxisVector, false);
}

void AHeroPlayerController::OnCommandSelectArmy(const FInputActionValue& Value)
{
	ArmyCommand->SelectWholeArmy();
}

void AHeroPlayerController::OnCommandSelectIdleWorkers(const FInputActionValue& Value)
{
	ArmyCommand->SelectIdleWorkers();
}

void AHeroPlayerController::OnCommandOrder(const FInputActionValue& Value)
{
	FHitResult Hit;
	if (!GetCommandCursorHit(Hit))
	{
		return;
	}

	// Local feedback right away; the server decides what the order actually does.
	if (ArmyCommand->HandleOrderClick(Hit))
	{
		DrawDebugSphere(GetWorld(), Hit.ImpactPoint, 40.f, 12, FColor::Green, false, 0.75f);
	}
}

bool AHeroPlayerController::GetCommandCursorHit(FHitResult& OutHit) const
{
	float MouseX = 0.f;
	float MouseY = 0.f;
	if (bShowMouseCursor && GetMousePosition(MouseX, MouseY))
	{
		return GetHitResultAtScreenPosition(FVector2D(MouseX, MouseY), ECC_Visibility, false, OutHit);
	}

	// No mouse (gamepad): use the centre of the screen as the cursor.
	int32 SizeX = 0;
	int32 SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	return GetHitResultAtScreenPosition(FVector2D(SizeX * 0.5f, SizeY * 0.5f), ECC_Visibility, false, OutHit);
}

// ---------------------------------------------------------------------------------------------
// Tick: apply command camera movement
// ---------------------------------------------------------------------------------------------

void AHeroPlayerController::OnMenu(const FInputActionValue& Value)
{
	ServerRequestPause(!IsPaused());
}

void AHeroPlayerController::OnRestart(const FInputActionValue& Value)
{
	ServerRequestRestart();
}

void AHeroPlayerController::ServerRequestPause_Implementation(bool bPause)
{
	if (AHeroRTSGameMode* GameMode = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
	{
		GameMode->RequestPause(this, bPause);
	}
}

void AHeroPlayerController::ServerRequestRestart_Implementation()
{
	if (AHeroRTSGameMode* GameMode = GetWorld()->GetAuthGameMode<AHeroRTSGameMode>())
	{
		GameMode->RequestRestart(this);
	}
}

void AHeroPlayerController::UpdateMenuContext()
{
	if (!IsLocalController() || !MenuContext)
	{
		return;
	}
	const AHeroRTSGameState* GS = GetWorld()->GetGameState<AHeroRTSGameState>();
	const bool bWant = IsPaused() || (GS && GS->IsMatchWon());
	if (bWant == bMenuContextActive)
	{
		return;
	}
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		bMenuContextActive = bWant;
		bWant ? Subsystem->AddMappingContext(MenuContext, 100) : Subsystem->RemoveMappingContext(MenuContext);
	}
}

void AHeroPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	UpdateMenuContext();

	if (AppliedViewMode != EHeroViewMode::Command || !CommandCamera)
	{
		return;
	}

	FVector2D Pan = PendingPan;

	if (bEdgePanEnabled)
	{
		float MouseX = 0.f;
		float MouseY = 0.f;
		int32 SizeX = 0;
		int32 SizeY = 0;
		GetViewportSize(SizeX, SizeY);
		if (SizeX > 0 && SizeY > 0 && GetMousePosition(MouseX, MouseY))
		{
			const float U = MouseX / SizeX;
			const float V = MouseY / SizeY;
			if (U < EdgePanMargin)        { Pan.X -= 1.f; }
			if (U > 1.f - EdgePanMargin)  { Pan.X += 1.f; }
			if (V < EdgePanMargin)        { Pan.Y += 1.f; } // screen top = forward
			if (V > 1.f - EdgePanMargin)  { Pan.Y -= 1.f; }
		}
	}

	// Pan faster when zoomed out so the screen moves at a similar visual speed.
	const float SpeedScale = FMath::Lerp(1.f, 3.f, CommandCamera->GetZoomAlpha());
	CommandCamera->Pan(Pan, PanSpeed * SpeedScale * DeltaTime);
	CommandCamera->Zoom(PendingZoomAxis * ZoomAxisSpeed * DeltaTime);
	CommandCamera->Rotate(PendingRotate * RotateSpeed * DeltaTime);

	PendingPan = FVector2D::ZeroVector;
	PendingZoomAxis = 0.f;
	PendingRotate = 0.f;
}
