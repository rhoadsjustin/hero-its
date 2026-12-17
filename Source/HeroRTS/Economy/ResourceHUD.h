#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Game/HeroRTSTypes.h"
#include "ResourceHUD.generated.h"

class AHeroRTSPlayerState;

/**
 * Draws the local player's wood and stone counts in the top-left corner. The counts are cached
 * from AHeroRTSPlayerState::OnResourcesChanged, not polled every frame.
 *
 * GUESS: a plain canvas HUD for milestone 1. It can become a UMG widget once there is art;
 * other pieces can subclass this HUD to draw their own panels.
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

	/** Second line: age, hero level and XP, army and workers. */
	FString GetStatusText() const;

	/** Match clock text, "m:ss" (or "h:mm:ss" past an hour). */
	static FString FormatMatchClock(float Seconds);

	/** "Victory" or "Defeat" once a team has won; empty while the match is on. */
	static FString GetResultTitle(int32 WinningTeam, uint8 MyTeam);

	/** End-of-match stat lines for one player. */
	static TArray<FString> GetStatsLines(const FHeroRTSMatchStats& Stats, float MatchSeconds);

	/** "Respawning in 12 s", the no-respawn notice, or empty while the hero lives. */
	static FString GetRespawnText(float SecondsLeft, bool bHeroAlive);
	/** "Selected: 3 soldiers, 1 worker", or empty when nothing is selected. */
	static FString GetSelectionText(int32 Units, int32 Workers);

	/** Command view key help, including the Age 2 price. Empty in third person. */
	FString GetCommandHelpText() const;

private:
	/** Darkened screen with a title, lines under it and a key prompt at the bottom. */
	void DrawCentrePanel(const FString& Title, const FLinearColor& TitleColor, const TArray<FString>& Lines, const FString& Prompt);

	void HandleResourcesChanged(AHeroRTSPlayerState* PlayerState);
	void Unbind();

	TWeakObjectPtr<AHeroRTSPlayerState> BoundPlayerState;
	FDelegateHandle ResourcesChangedHandle;
	FResourceAmount Shown;
};
