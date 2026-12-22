#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Game/HeroRTSTypes.h"
#include "ResourceHUD.generated.h"

class AHeroPlayerController;
class AHeroRTSPlayerState;
class FHeroCanvas;
class UHeroMenuComponent;

/** What the "next step" line looks at. Plain values, so the advice can be tested without a match. */
struct FHeroObjectiveInput
{
	bool bCommandView = false;
	bool bHasTownHall = false;
	bool bTownHallLost = false;
	bool bHasBarracks = false;
	int32 ArmySize = 0;
	EFactionAge Age = EFactionAge::Age1;
	bool bCanAffordAge = false;
	bool bEnemyTownHallStanding = true;
};

/**
 * The whole in-match screen, drawn on the canvas in 1080p units (see FHeroCanvas) and sized to be
 * read from a sofa: resources and army (top left), clock (top right) with the next step under it,
 * the hero's health, level and abilities (bottom), command view's build and train costs, health
 * bars and damage numbers over the world, alerts, and the menus.
 *
 * Resource counts are cached from AHeroRTSPlayerState::OnResourcesChanged, not polled.
 */
UCLASS()
class HERORTS_API AResourceHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Starts following PlayerState's resources. Called on its own once the player state exists. */
	void BindToPlayerState(AHeroRTSPlayerState* PlayerState);

	/** The counts as last broadcast. */
	const FResourceAmount& GetShownResources() const { return Shown; }

	/** The line drawn on screen, e.g. "Wood 120   Stone 40". */
	FString GetCountsText() const;

	/** Match clock text, "m:ss" (or "h:mm:ss" past an hour). */
	static FString FormatMatchClock(float Seconds);

	/** "Victory" or "Defeat" once a team has won; empty while the match is on. */
	static FString GetResultTitle(int32 WinningTeam, uint8 MyTeam);

	/** End-of-match stat lines for one player. */
	static TArray<FString> GetStatsLines(const FHeroRTSMatchStats& Stats, float MatchSeconds);

	/** "Selected: 3 soldiers, 1 worker", or empty when nothing is selected. */
	static FString GetSelectionText(int32 Units, int32 Workers);

	/** "Respawning in 12 s", the no-respawn notice, or empty while the hero lives. */
	static FString GetRespawnText(float SecondsLeft, bool bHeroAlive);

	/** One line on what to do next, naming the button for it. */
	static FString GetObjectiveText(const FHeroObjectiveInput& Input, bool bGamepad);

private:
	FHeroObjectiveInput ReadObjectiveInput() const;

	void DrawWorldBars(const FHeroCanvas& Draw);
	void DrawDamageNumbers(const FHeroCanvas& Draw);
	void DrawResources(const FHeroCanvas& Draw);
	void DrawClockAndObjective(const FHeroCanvas& Draw);
	void DrawHeroPanel(const FHeroCanvas& Draw);
	void DrawAbilities(const FHeroCanvas& Draw);
	void DrawCommandBar(const FHeroCanvas& Draw);
	void DrawSelection(const FHeroCanvas& Draw);
	void DrawAlerts(const FHeroCanvas& Draw);
	void DrawHurt(const FHeroCanvas& Draw);
	void DrawMenu(const FHeroCanvas& Draw, UHeroMenuComponent& Menu);
	void DrawControls(const FHeroCanvas& Draw, float Top);

	/** True when Location is in front of the camera; Out is in 1080p units. */
	bool ToScreen(const FHeroCanvas& Draw, const FVector& Location, FVector2D& Out) const;

	const AHeroPlayerController* GetHeroController() const;
	bool IsInCommandView() const;

	bool bGamepad = false;

	void HandleResourcesChanged(AHeroRTSPlayerState* PlayerState);
	void Unbind();

	TWeakObjectPtr<AHeroRTSPlayerState> BoundPlayerState;
	FDelegateHandle ResourcesChangedHandle;
	FResourceAmount Shown;
};
