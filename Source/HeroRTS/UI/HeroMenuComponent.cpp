#include "UI/HeroMenuComponent.h"

#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Feedback/HeroFeedbackSubsystem.h"
#include "Game/HeroRTSGameMode.h"
#include "Game/HeroRTSGameState.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Player/HeroPlayerController.h"

namespace
{
	/** Above every gameplay context, so a menu button does nothing else underneath. */
	constexpr int32 MenuContextPriority = 100;

	/** Players are mashing attack when a match ends; don't let that skip the result. */
	constexpr double ResultGuardSeconds = 1.0;
}

UHeroMenuComponent::UHeroMenuComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
}

AHeroPlayerController* UHeroMenuComponent::GetController() const
{
	return Cast<AHeroPlayerController>(GetOwner());
}

// ---------------------------------------------------------------------------------------------
// Contents
// ---------------------------------------------------------------------------------------------

TArray<EHeroMenuItem> UHeroMenuComponent::BuildItems(EHeroMenuScreen ForScreen, bool bCanRestart, bool bCanQuit)
{
	TArray<EHeroMenuItem> Result;
	switch (ForScreen)
	{
	case EHeroMenuScreen::Start:
		Result = { EHeroMenuItem::StartMatch, EHeroMenuItem::Controls };
		break;
	case EHeroMenuScreen::Pause:
		Result = { EHeroMenuItem::Resume, EHeroMenuItem::Controls };
		if (bCanRestart)
		{
			Result.Add(EHeroMenuItem::Restart);
		}
		break;
	case EHeroMenuScreen::Result:
		if (bCanRestart)
		{
			Result.Add(EHeroMenuItem::PlayAgain);
		}
		break;
	case EHeroMenuScreen::Controls:
		return { EHeroMenuItem::Back };
	case EHeroMenuScreen::None:
		return {};
	}
	if (bCanQuit)
	{
		Result.Add(EHeroMenuItem::Quit);
	}
	return Result;
}

FString UHeroMenuComponent::GetItemLabel(EHeroMenuItem Item)
{
	switch (Item)
	{
	case EHeroMenuItem::StartMatch: return TEXT("Start match");
	case EHeroMenuItem::Resume: return TEXT("Resume");
	case EHeroMenuItem::PlayAgain: return TEXT("Play again");
	case EHeroMenuItem::Restart: return TEXT("Restart match");
	case EHeroMenuItem::Controls: return TEXT("Controls");
	case EHeroMenuItem::Quit: return TEXT("Quit game");
	case EHeroMenuItem::Back: return TEXT("Back");
	}
	return FString();
}

int32 UHeroMenuComponent::Step(int32 From, int32 Delta, int32 Count)
{
	return Count > 0 ? ((From + Delta) % Count + Count) % Count : 0;
}

// ---------------------------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------------------------

void UHeroMenuComponent::SetupInput()
{
	AHeroPlayerController* PC = GetController();
	UEnhancedInputComponent* Input = PC ? Cast<UEnhancedInputComponent>(PC->InputComponent) : nullptr;
	if (!Input)
	{
		return;
	}
	if (!MenuContext)
	{
		auto MakeAction = [this](const TCHAR* Name)
		{
			UInputAction* Action = NewObject<UInputAction>(this, FName(Name));
			Action->ValueType = EInputActionValueType::Boolean;
			Action->bTriggerWhenPaused = true;
			return Action;
		};
		UpAction = MakeAction(TEXT("IA_MenuUp"));
		DownAction = MakeAction(TEXT("IA_MenuDown"));
		ConfirmAction = MakeAction(TEXT("IA_MenuConfirm"));
		ClickAction = MakeAction(TEXT("IA_MenuClick"));
		BackAction = MakeAction(TEXT("IA_MenuBack"));

		MenuContext = NewObject<UInputMappingContext>(this, TEXT("IMC_HeroMenu"));
		for (const FKey& Key : { EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up })
		{
			MenuContext->MapKey(UpAction, Key);
		}
		for (const FKey& Key : { EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down })
		{
			MenuContext->MapKey(DownAction, Key);
		}
		MenuContext->MapKey(ConfirmAction, EKeys::Enter);
		MenuContext->MapKey(ConfirmAction, EKeys::Gamepad_FaceButton_Bottom);
		MenuContext->MapKey(ClickAction, EKeys::LeftMouseButton);
		MenuContext->MapKey(BackAction, EKeys::BackSpace);
		MenuContext->MapKey(BackAction, EKeys::Gamepad_FaceButton_Right);
	}
	Input->BindAction(UpAction, ETriggerEvent::Started, this, &ThisClass::OnMenuUp);
	Input->BindAction(DownAction, ETriggerEvent::Started, this, &ThisClass::OnMenuDown);
	Input->BindAction(ConfirmAction, ETriggerEvent::Started, this, &ThisClass::OnConfirm);
	Input->BindAction(ClickAction, ETriggerEvent::Started, this, &ThisClass::OnClick);
	Input->BindAction(BackAction, ETriggerEvent::Started, this, &ThisClass::OnBack);
}

void UHeroMenuComponent::Move(int32 Delta)
{
	if (IsOpen() && Items.Num() > 1)
	{
		Selected = Step(Selected, Delta, Items.Num());
		if (UHeroFeedbackSubsystem* Feedback = UHeroFeedbackSubsystem::Get(this))
		{
			Feedback->PlayUISound(EHeroSound::MenuMove);
		}
	}
}

void UHeroMenuComponent::OnMenuUp(const FInputActionValue& Value)
{
	Move(-1);
}

void UHeroMenuComponent::OnMenuDown(const FInputActionValue& Value)
{
	Move(1);
}

void UHeroMenuComponent::OnConfirm(const FInputActionValue& Value)
{
	ConfirmSelected();
}

void UHeroMenuComponent::OnClick(const FInputActionValue& Value)
{
	const int32 Under = FindItemUnderMouse();
	if (Under != INDEX_NONE)
	{
		Selected = Under;
		ConfirmSelected();
	}
}

void UHeroMenuComponent::OnBack(const FInputActionValue& Value)
{
	if (Screen == EHeroMenuScreen::Controls)
	{
		bShowControls = false;
	}
	else if (Screen == EHeroMenuScreen::Pause)
	{
		GetController()->ServerRequestPause(false);
	}
}

bool UHeroMenuComponent::SelectAndConfirm(EHeroMenuItem Item)
{
	const int32 Index = Items.Find(Item);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	Selected = Index;
	ConfirmSelected();
	return true;
}

void UHeroMenuComponent::ConfirmSelected()
{
	AHeroPlayerController* PC = GetController();
	if (!PC || !Items.IsValidIndex(Selected))
	{
		return;
	}
	if (Screen == EHeroMenuScreen::Result && FPlatformTime::Seconds() - OpenedAt < ResultGuardSeconds)
	{
		return;
	}
	if (UHeroFeedbackSubsystem* Feedback = UHeroFeedbackSubsystem::Get(this))
	{
		Feedback->PlayUISound(EHeroSound::MenuConfirm);
	}
	switch (Items[Selected])
	{
	case EHeroMenuItem::StartMatch:
	case EHeroMenuItem::Resume:
		PC->ServerRequestPause(false);
		break;
	case EHeroMenuItem::PlayAgain:
	case EHeroMenuItem::Restart:
		PC->ServerRequestRestart();
		break;
	case EHeroMenuItem::Controls:
		bShowControls = true;
		break;
	case EHeroMenuItem::Back:
		bShowControls = false;
		break;
	case EHeroMenuItem::Quit:
		UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		break;
	}
}

// ---------------------------------------------------------------------------------------------
// Which screen is up
// ---------------------------------------------------------------------------------------------

EHeroMenuScreen UHeroMenuComponent::FindScreen() const
{
	const AHeroPlayerController* PC = GetController();
	const AHeroRTSGameState* GS = GetWorld() ? GetWorld()->GetGameState<AHeroRTSGameState>() : nullptr;
	if (!PC || !GS)
	{
		return EHeroMenuScreen::None;
	}
	if (GS->IsMatchWon())
	{
		return EHeroMenuScreen::Result;
	}
	if (!PC->IsPaused())
	{
		return EHeroMenuScreen::None;
	}
	if (bShowControls)
	{
		return EHeroMenuScreen::Controls;
	}
	return GS->IsWaitingToStart() ? EHeroMenuScreen::Start : EHeroMenuScreen::Pause;
}

void UHeroMenuComponent::OpenScreen(EHeroMenuScreen NewScreen)
{
	AHeroPlayerController* PC = GetController();
	const bool bWasOpen = IsOpen();
	const bool bCameBack = Screen == EHeroMenuScreen::Controls;
	Screen = NewScreen;

	const AHeroRTSGameState* GS = GetWorld()->GetGameState<AHeroRTSGameState>();
	const int32 Humans = GS ? GS->PlayerArray.Num() : 1;
	// A console game is closed from the console's own menu.
	Items = BuildItems(Screen, AHeroRTSGameMode::IsRestartAllowed(Humans, GS && GS->IsMatchWon()), PLATFORM_DESKTOP != 0);
	Selected = bCameBack ? FMath::Max(0, Items.Find(EHeroMenuItem::Controls)) : 0;
	ItemRects.Reset();
	OpenedAt = FPlatformTime::Seconds();
	if (!IsOpen())
	{
		bShowControls = false;
	}

	if (IsOpen() == bWasOpen)
	{
		return;
	}
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
	{
		IsOpen() ? Subsystem->AddMappingContext(MenuContext, MenuContextPriority) : Subsystem->RemoveMappingContext(MenuContext);
	}
	// The mouse can point at the menu. Command view shows the cursor anyway, so leave it alone there.
	if (!PC->IsInCommandView())
	{
		PC->SetShowMouseCursor(IsOpen());
		if (IsOpen())
		{
			FInputModeGameAndUI Mode;
			Mode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(Mode);
		}
		else
		{
			PC->SetInputMode(FInputModeGameOnly());
		}
	}
}

int32 UHeroMenuComponent::FindItemUnderMouse() const
{
	float X = 0.f;
	float Y = 0.f;
	const AHeroPlayerController* PC = GetController();
	if (!PC || !PC->GetMousePosition(X, Y))
	{
		return INDEX_NONE;
	}
	return ItemRects.IndexOfByPredicate([X, Y](const FBox2D& Rect) { return Rect.IsInside(FVector2D(X, Y)); });
}

void UHeroMenuComponent::FollowMouse()
{
	float X = 0.f;
	float Y = 0.f;
	if (!GetController()->GetMousePosition(X, Y) || LastMouse.Equals(FVector2D(X, Y), 0.5))
	{
		return; // only a moving mouse changes the selection, so it doesn't fight the pad
	}
	LastMouse = FVector2D(X, Y);
	const int32 Under = FindItemUnderMouse();
	if (Items.IsValidIndex(Under))
	{
		Selected = Under;
	}
}

void UHeroMenuComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const AHeroPlayerController* PC = GetController();
	if (!PC || !PC->IsLocalController() || !MenuContext)
	{
		return;
	}
	const EHeroMenuScreen Wanted = FindScreen();
	if (Wanted != Screen)
	{
		OpenScreen(Wanted);
	}
	if (IsOpen())
	{
		FollowMouse();
	}
}
