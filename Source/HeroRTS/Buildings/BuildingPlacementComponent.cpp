#include "Buildings/BuildingPlacementComponent.h"

#include "Buildings/BuildingGhost.h"
#include "Buildings/HeroBarracks.h"
#include "Buildings/HeroBuilding.h"
#include "Buildings/HeroTownHall.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "HeroRTS.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Player/HeroPlayerController.h"
#include "Progression/HeroProgressionComponent.h"

namespace
{
	UInputAction* MakePlacementAction(UObject* Outer, const TCHAR* Name)
	{
		UInputAction* Action = NewObject<UInputAction>(Outer, FName(Name));
		Action->ValueType = EInputActionValueType::Boolean;
		return Action;
	}

	// Above the controller's contexts (global 1, third person / command 0).
	constexpr int32 HotkeyPriority = 2;
	constexpr int32 PlacingPriority = 3;
}

UBuildingPlacementComponent::UBuildingPlacementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

APlayerController* UBuildingPlacementComponent::GetPC() const
{
	return Cast<APlayerController>(GetOwner());
}

AHeroRTSPlayerState* UBuildingPlacementComponent::GetHeroPlayerState() const
{
	const APlayerController* PC = GetPC();
	return PC ? PC->GetPlayerState<AHeroRTSPlayerState>() : nullptr;
}

bool UBuildingPlacementComponent::IsInCommandView() const
{
	const AHeroRTSPlayerState* PS = GetHeroPlayerState();
	return PS && PS->GetViewMode() == EHeroViewMode::Command;
}

TSubclassOf<AHeroBuilding> UBuildingPlacementComponent::GetBuildableClass(int32 Index) const
{
	const TArray<TSoftClassPtr<AHeroBuilding>>& Classes = GetDefault<UBuildingPlacementSettings>()->BuildableClasses;
	return Classes.IsValidIndex(Index) ? Classes[Index].LoadSynchronous() : nullptr;
}

// ---------------------------------------------------------------------------------------------
// Lifetime and input
// ---------------------------------------------------------------------------------------------

void UBuildingPlacementComponent::BeginPlay()
{
	Super::BeginPlay();

	APlayerController* PC = GetPC();
	if (PC && PC->IsLocalController())
	{
		SetupLocalInput();
		SetComponentTickEnabled(true);
	}
}

void UBuildingPlacementComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelPlacement();
	if (Ghost)
	{
		Ghost->Destroy();
		Ghost = nullptr;
	}

	if (APlayerController* PC = GetPC())
	{
		if (PlacementInput)
		{
			PC->PopInputComponent(PlacementInput);
		}
		if (const ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				Subsystem->RemoveMappingContext(HotkeyContext);
				Subsystem->RemoveMappingContext(PlacingContext);
			}
		}
	}
	Super::EndPlay(EndPlayReason);
}

void UBuildingPlacementComponent::SetupLocalInput()
{
	APlayerController* PC = GetPC();
	if (PlacementInput || !PC)
	{
		return;
	}

	BuildSlot1Action = MakePlacementAction(this, TEXT("IA_BuildSlot1"));
	BuildSlot2Action = MakePlacementAction(this, TEXT("IA_BuildSlot2"));
	BuildSlot3Action = MakePlacementAction(this, TEXT("IA_BuildSlot3"));
	BuildCycleAction = MakePlacementAction(this, TEXT("IA_BuildCycle"));
	ConfirmAction    = MakePlacementAction(this, TEXT("IA_BuildConfirm"));
	CancelAction     = MakePlacementAction(this, TEXT("IA_BuildCancel"));
	RotateAction     = MakePlacementAction(this, TEXT("IA_BuildRotate"));
	TrainAction      = MakePlacementAction(this, TEXT("IA_TrainUnit"));
	TrainWorkerAction = MakePlacementAction(this, TEXT("IA_TrainWorker"));
	AdvanceAgeAction = MakePlacementAction(this, TEXT("IA_AdvanceAge"));

	// Active in command view only, so these keys stay free for the hero in third person.
	HotkeyContext = NewObject<UInputMappingContext>(this, TEXT("IMC_BuildHotkeys"));
	HotkeyContext->MapKey(BuildSlot1Action, EKeys::One);
	HotkeyContext->MapKey(BuildSlot2Action, EKeys::Two);
	HotkeyContext->MapKey(BuildSlot3Action, EKeys::Three);
	HotkeyContext->MapKey(BuildCycleAction, EKeys::Gamepad_DPad_Up);
	HotkeyContext->MapKey(TrainAction, EKeys::T);
	HotkeyContext->MapKey(TrainAction, EKeys::Gamepad_FaceButton_Top);
	HotkeyContext->MapKey(TrainWorkerAction, EKeys::V);
	HotkeyContext->MapKey(TrainWorkerAction, EKeys::Gamepad_DPad_Down);
	HotkeyContext->MapKey(AdvanceAgeAction, EKeys::U);
	HotkeyContext->MapKey(AdvanceAgeAction, EKeys::Gamepad_DPad_Right);

	// Active only while a ghost is out. Wins over the command context's select and order.
	PlacingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_BuildPlacing"));
	PlacingContext->MapKey(ConfirmAction, EKeys::LeftMouseButton);
	PlacingContext->MapKey(ConfirmAction, EKeys::Gamepad_FaceButton_Bottom);
	PlacingContext->MapKey(CancelAction, EKeys::RightMouseButton);
	PlacingContext->MapKey(CancelAction, EKeys::Escape);
	PlacingContext->MapKey(CancelAction, EKeys::Gamepad_FaceButton_Right);
	PlacingContext->MapKey(RotateAction, EKeys::R);
	PlacingContext->MapKey(RotateAction, EKeys::Gamepad_RightShoulder);

	PlacementInput = NewObject<UEnhancedInputComponent>(PC, TEXT("BuildingPlacementInput"));
	PlacementInput->RegisterComponent();
	PlacementInput->BindAction(BuildSlot1Action, ETriggerEvent::Started, this, &ThisClass::OnBuildSlot1);
	PlacementInput->BindAction(BuildSlot2Action, ETriggerEvent::Started, this, &ThisClass::OnBuildSlot2);
	PlacementInput->BindAction(BuildSlot3Action, ETriggerEvent::Started, this, &ThisClass::OnBuildSlot3);
	PlacementInput->BindAction(BuildCycleAction, ETriggerEvent::Started, this, &ThisClass::OnBuildCycle);
	PlacementInput->BindAction(ConfirmAction, ETriggerEvent::Started, this, &ThisClass::OnConfirm);
	PlacementInput->BindAction(CancelAction, ETriggerEvent::Started, this, &ThisClass::OnCancel);
	PlacementInput->BindAction(RotateAction, ETriggerEvent::Started, this, &ThisClass::OnRotate);
	PlacementInput->BindAction(TrainAction, ETriggerEvent::Started, this, &ThisClass::OnTrain);
	PlacementInput->BindAction(TrainWorkerAction, ETriggerEvent::Started, this, &ThisClass::OnTrainWorker);
	PlacementInput->BindAction(AdvanceAgeAction, ETriggerEvent::Started, this, &ThisClass::OnAdvanceAge);
	PC->PushInputComponent(PlacementInput);
}

void UBuildingPlacementComponent::SetPlacingContextActive(bool bActive)
{
	if (bActive == bPlacingContextActive)
	{
		return;
	}
	bPlacingContextActive = bActive;

	const APlayerController* PC = GetPC();
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Subsystem || !PlacingContext)
	{
		return;
	}
	if (bActive)
	{
		Subsystem->AddMappingContext(PlacingContext, PlacingPriority);
	}
	else
	{
		Subsystem->RemoveMappingContext(PlacingContext);
	}
}

// ---------------------------------------------------------------------------------------------
// Ghost (local)
// ---------------------------------------------------------------------------------------------

void UBuildingPlacementComponent::BeginPlacement(int32 Index)
{
	const TSubclassOf<AHeroBuilding> Class = GetBuildableClass(Index);
	if (!Class || !IsInCommandView())
	{
		return;
	}

	if (!Ghost)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		Ghost = GetWorld()->SpawnActor<ABuildingGhost>(ABuildingGhost::StaticClass(), FTransform::Identity, Params);
	}
	if (!Ghost)
	{
		return;
	}

	PlacingIndex = Index;
	Ghost->SetFootprint(AHeroBuilding::GetFootprintOf(Class));
	Ghost->SetActorHiddenInGame(false);
	SetPlacingContextActive(true);
}

void UBuildingPlacementComponent::CancelPlacement()
{
	PlacingIndex = INDEX_NONE;
	if (Ghost)
	{
		Ghost->SetActorHiddenInGame(true);
	}
	SetPlacingContextActive(false);
}

void UBuildingPlacementComponent::RotateGhost()
{
	GhostYaw = HeroBuildingPlacement::SnapYaw(GhostYaw + 90.f);
}

void UBuildingPlacementComponent::ConfirmPlacement()
{
	if (!IsPlacing())
	{
		return;
	}
	if (PreviewResult != EBuildingPlaceResult::Ok)
	{
		ClientPlacementRefused_Implementation(PreviewResult);
		return;
	}
	ServerPlaceBuilding(PlacingIndex, LastCursorGround, GhostYaw);
	// GUESS: one building per placement. Holding a key to place several can come later.
	CancelPlacement();
}

void UBuildingPlacementComponent::OnBuildCycle(const FInputActionValue& Value)
{
	const int32 Num = GetDefault<UBuildingPlacementSettings>()->BuildableClasses.Num();
	if (Num > 0)
	{
		BeginPlacement(IsPlacing() ? (PlacingIndex + 1) % Num : 0);
	}
}

bool UBuildingPlacementComponent::GetCursorGround(FHitResult& OutHit) const
{
	const APlayerController* PC = GetPC();
	if (!PC)
	{
		return false;
	}
	// Same cursor as selection and orders: the mouse, or the screen-centre reticle on a pad.
	if (const AHeroPlayerController* HeroPC = Cast<AHeroPlayerController>(PC))
	{
		return HeroPC->GetCommandCursorHit(OutHit);
	}
	float MouseX = 0.f;
	float MouseY = 0.f;
	if (PC->bShowMouseCursor && PC->GetMousePosition(MouseX, MouseY))
	{
		return PC->GetHitResultAtScreenPosition(FVector2D(MouseX, MouseY), ECC_Visibility, false, OutHit);
	}
	int32 SizeX = 0;
	int32 SizeY = 0;
	PC->GetViewportSize(SizeX, SizeY);
	return PC->GetHitResultAtScreenPosition(FVector2D(SizeX * 0.5f, SizeY * 0.5f), ECC_Visibility, false, OutHit);
}

void UBuildingPlacementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Hotkeys exist only in command view; leaving it drops any ghost.
	const bool bCommand = IsInCommandView();
	if (const APlayerController* PC = GetPC())
	{
		if (const ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				if (HotkeyContext && bCommand != Subsystem->HasMappingContext(HotkeyContext))
				{
					bCommand ? Subsystem->AddMappingContext(HotkeyContext, HotkeyPriority)
					         : Subsystem->RemoveMappingContext(HotkeyContext);
				}
			}
		}
	}
	if (!bCommand)
	{
		if (IsPlacing())
		{
			CancelPlacement();
		}
		return;
	}
	if (!IsPlacing() || !Ghost)
	{
		return;
	}

	FHitResult Hit;
	if (GetCursorGround(Hit))
	{
		LastCursorGround = Hit.ImpactPoint;
	}

	FVector Ground;
	PreviewResult = HeroBuildingPlacement::CanPlace(GetWorld(), GetHeroPlayerState(),
		GetBuildableClass(PlacingIndex), LastCursorGround, GhostYaw, &Ground);
	const bool bOk = PreviewResult == EBuildingPlaceResult::Ok;
	Ghost->SetGroundTransform(bOk ? Ground : HeroBuildingPlacement::SnapToGrid(LastCursorGround),
		HeroBuildingPlacement::SnapYaw(GhostYaw));
	Ghost->SetValid(bOk);
}

// ---------------------------------------------------------------------------------------------
// Server
// ---------------------------------------------------------------------------------------------

AHeroBuilding* UBuildingPlacementComponent::PlaceOnServer(int32 Index, const FVector& GroundLocation, float Yaw,
	EBuildingPlaceResult& OutResult)
{
	return HeroBuildingPlacement::Place(GetWorld(), GetHeroPlayerState(), GetBuildableClass(Index),
		GroundLocation, Yaw, OutResult);
}

void UBuildingPlacementComponent::ServerPlaceBuilding_Implementation(int32 Index, FVector_NetQuantize GroundLocation, float Yaw)
{
	EBuildingPlaceResult Result = EBuildingPlaceResult::NotAllowed;
	// The server owns the rules: building is a command view action.
	if (IsInCommandView())
	{
		PlaceOnServer(Index, GroundLocation, Yaw, Result);
	}
	if (Result != EBuildingPlaceResult::Ok)
	{
		UE_LOG(LogHeroRTS, Log, TEXT("%s: placement refused (%s), net mode %d, command view %d"), *GetNameSafe(GetOwner()),
			*UEnum::GetValueAsString(Result), static_cast<int32>(GetNetMode()), IsInCommandView() ? 1 : 0);
		ClientPlacementRefused(Result);
	}
}

void UBuildingPlacementComponent::OnTrain(const FInputActionValue& Value)
{
	RequestTrainUnit();
}

void UBuildingPlacementComponent::OnTrainWorker(const FInputActionValue& Value)
{
	RequestTrainWorker();
}

void UBuildingPlacementComponent::OnAdvanceAge(const FInputActionValue& Value)
{
	RequestAdvanceAge();
}

AHeroTownHall* UBuildingPlacementComponent::FindMyTownHall(bool bUnderCursorOnly) const
{
	const AHeroRTSPlayerState* PS = GetHeroPlayerState();
	if (!PS)
	{
		return nullptr;
	}
	FHitResult Hit;
	if (GetCursorGround(Hit))
	{
		AHeroTownHall* Under = Cast<AHeroTownHall>(Hit.GetActor());
		if (Under && Under->GetOwningPlayer() == PS && !Under->IsDestroyed())
		{
			return Under;
		}
	}
	if (bUnderCursorOnly)
	{
		return nullptr;
	}
	for (TActorIterator<AHeroTownHall> It(GetWorld()); It; ++It)
	{
		if (It->GetOwningPlayer() == PS && !It->IsDestroyed())
		{
			return *It;
		}
	}
	return nullptr;
}

void UBuildingPlacementComponent::RequestTrainWorker()
{
	if (AHeroTownHall* TownHall = FindMyTownHall(false))
	{
		ServerQueueWorker(TownHall);
	}
}

void UBuildingPlacementComponent::ServerQueueWorker_Implementation(AHeroTownHall* TownHall)
{
	if (!TownHall || TownHall->GetOwningPlayer() != GetHeroPlayerState())
	{
		return;
	}
	const EBarracksTrainResult Result = TownHall->QueueWorker();
	UE_LOG(LogHeroRTS, Log, TEXT("Train worker at %s: %s"), *TownHall->GetName(), *UEnum::GetValueAsString(Result));
}

void UBuildingPlacementComponent::RequestAdvanceAge()
{
	AHeroRTSPlayerState* PS = GetHeroPlayerState();
	UHeroProgressionComponent* Progression = PS ? PS->FindComponentByClass<UHeroProgressionComponent>() : nullptr;
	if (!Progression)
	{
		return;
	}
	if (!Progression->CanAdvanceAge() && GEngine)
	{
		// Local hint only; the server checks again.
		GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Red, TEXT("Cannot advance the age yet"));
	}
	// The player state is owned by this controller, so the server RPC goes through.
	Progression->ServerRequestAdvanceAge();
}

void UBuildingPlacementComponent::RequestTrainUnit()
{
	const AHeroRTSPlayerState* PS = GetHeroPlayerState();
	if (!PS)
	{
		return;
	}

	// T over our town hall trains a worker there.
	if (AHeroTownHall* TownHall = FindMyTownHall(true))
	{
		ServerQueueWorker(TownHall);
		return;
	}

	// The barracks under the cursor if it is ours, otherwise the first one we own.
	AHeroBarracks* Target = nullptr;
	FHitResult Hit;
	if (GetCursorGround(Hit))
	{
		AHeroBarracks* Under = Cast<AHeroBarracks>(Hit.GetActor());
		if (Under && Under->GetOwningPlayer() == PS && !Under->IsDestroyed())
		{
			Target = Under;
		}
	}
	for (TActorIterator<AHeroBarracks> It(GetWorld()); It && !Target; ++It)
	{
		if (It->GetOwningPlayer() == PS && !It->IsDestroyed())
		{
			Target = *It;
		}
	}
	if (Target)
	{
		ServerQueueUnit(Target);
	}
}

void UBuildingPlacementComponent::ServerQueueUnit_Implementation(AHeroBarracks* Barracks)
{
	if (!Barracks || Barracks->GetOwningPlayer() != GetHeroPlayerState())
	{
		return;
	}
	const EBarracksTrainResult Result = Barracks->QueueUnit();
	UE_LOG(LogHeroRTS, Log, TEXT("Train at %s: %s"), *Barracks->GetName(), *UEnum::GetValueAsString(Result));
}

void UBuildingPlacementComponent::ClientPlacementRefused_Implementation(EBuildingPlaceResult Result)
{
	const TCHAR* Reason = HeroBuildingPlacement::ResultToString(Result);
	UE_LOG(LogHeroRTS, Log, TEXT("Cannot build here: %s"), Reason);
	if (GEngine)
	{
		// STUB: a HUD message comes with the HUD work; an on-screen debug line for now.
		GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Red, FString::Printf(TEXT("Cannot build: %s"), Reason));
	}
}
