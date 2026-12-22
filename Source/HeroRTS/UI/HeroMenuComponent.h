#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HeroMenuComponent.generated.h"

class AHeroPlayerController;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

UENUM()
enum class EHeroMenuScreen : uint8
{
	None,
	/** Before the match: the game waits, paused, until the player starts it. */
	Start,
	Pause,
	/** Victory or defeat. */
	Result,
	/** The list of controls, reached from the others. */
	Controls
};

UENUM()
enum class EHeroMenuItem : uint8
{
	StartMatch,
	Resume,
	PlayAgain,
	Restart,
	Controls,
	Quit,
	Back
};

/**
 * The start, pause and end-of-match menus: which one is up, what is on it, and moving through it
 * with a pad, the keyboard or the mouse. AResourceHUD draws it. Local to the player who owns the
 * controller; anything that changes the match goes through the controller's server requests.
 */
UCLASS()
class HERORTS_API UHeroMenuComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHeroMenuComponent();

	/** Binds the menu's own keys. Called by the controller once it has an input component. */
	void SetupInput();

	EHeroMenuScreen GetScreen() const { return Screen; }
	bool IsOpen() const { return Screen != EHeroMenuScreen::None; }

	const TArray<EHeroMenuItem>& GetItems() const { return Items; }
	int32 GetSelected() const { return Selected; }

	/** The HUD reports where it drew each item, in screen pixels, so the mouse can point at them. */
	void SetItemRects(const TArray<FBox2D>& InRects) { ItemRects = InRects; }

	/** What a screen offers, first item selected. Items a player can't use are left out. */
	static TArray<EHeroMenuItem> BuildItems(EHeroMenuScreen ForScreen, bool bCanRestart, bool bCanQuit);
	static FString GetItemLabel(EHeroMenuItem Item);

	/** The next index after moving Delta steps, wrapping around. */
	static int32 Step(int32 From, int32 Delta, int32 Count);

	/** Does what the selected item says. */
	void ConfirmSelected();

	/** Picks Item if the open screen has it. For scripted runs. */
	bool SelectAndConfirm(EHeroMenuItem Item);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	AHeroPlayerController* GetController() const;
	EHeroMenuScreen FindScreen() const;
	void OpenScreen(EHeroMenuScreen NewScreen);
	void FollowMouse();
	int32 FindItemUnderMouse() const;

	void Move(int32 Delta);
	void OnMenuUp(const FInputActionValue& Value);
	void OnMenuDown(const FInputActionValue& Value);
	void OnConfirm(const FInputActionValue& Value);
	void OnClick(const FInputActionValue& Value);
	void OnBack(const FInputActionValue& Value);

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> MenuContext;
	UPROPERTY(Transient) TObjectPtr<UInputAction> UpAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DownAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ConfirmAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ClickAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> BackAction;

	EHeroMenuScreen Screen = EHeroMenuScreen::None;
	TArray<EHeroMenuItem> Items;
	TArray<FBox2D> ItemRects;
	int32 Selected = 0;
	bool bShowControls = false;
	FVector2D LastMouse = FVector2D(-1.f, -1.f);

	/** Real time the screen came up. The result screen ignores buttons for a moment after. */
	double OpenedAt = 0.0;
};
