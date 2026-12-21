#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/WorldSubsystem.h"
#include "HeroUiTour.generated.h"

class AHeroPlayerController;

/**
 * Walks through every screen a player sees and saves a picture of each: start screen, controls,
 * third person with a fight on, command view, pause and result. For checking the HUD by eye
 * without playing a match. Run by scripts/cloud/ui-tour.sh; exists only with -HeroUiTour.
 */
UCLASS()
class UHeroUiTour : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

private:
	/** Runs one step per call and returns the seconds to wait before the next, or a negative number to stop. */
	float RunStep(int32 Step);
	bool OnTicker(float DeltaSeconds);
	void Shot(const TCHAR* Name) const;
	void SetUpBattle(AHeroPlayerController* PC);

	/** Not a world timer: the tour also runs while the game is paused. */
	FTSTicker::FDelegateHandle Ticker;
	int32 NextStep = 0;
	float Wait = 1.5f;
};
