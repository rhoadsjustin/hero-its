#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "HeroNetCheck.generated.h"

class AHeroPlayerController;
class AHeroRTSPlayerState;

/**
 * Development only. A two-player smoke test over a real network connection, run headless by
 * scripts/cloud/nettest.sh: one process is a listen server (the host player), another joins it
 * as a client. Both start with -HeroNetCheck, and each spawns one of these locally.
 *
 * The client walks through the things a second player has to be able to do, all through the
 * server: get a hero, see its resources, switch to command view, place a town hall, train a
 * worker, move its hero, and be refused a pause (pausing is single-player only). Each step
 * logs NETCHECK|STEP|name|PASS or FAIL, then one NETCHECK|RESULT line.
 *
 * The host logs what it sees of the second player (NETCHECK|HOST lines) and leaves once the
 * client is done or gone.
 */
UCLASS(NotPlaceable, Transient)
class HERORTS_API AHeroNetCheckBot : public AActor
{
	GENERATED_BODY()

public:
	AHeroNetCheckBot();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

	void TickClient(float DeltaSeconds);
	void TickHost(float DeltaSeconds);

	/** Ends the current step (logged) and moves to the next. */
	void Pass(const FString& Details);
	void Fail(const FString& Details);
	void Finish();
	void Log(const TCHAR* Kind, const FString& Line) const;

	void Press(const FKey& Key);
	void Release(const FKey& Key);

	float WallTime() const;

	TObjectPtr<AHeroPlayerController> PC;
	TObjectPtr<AHeroRTSPlayerState> PS;

	int32 Step = 0;
	float StepStart = 0.f;
	float StartTime = 0.f;
	int32 Failures = 0;
	bool bDone = false;

	// Step scratch.
	int32 Attempts = 0;
	float LastAttempt = -100.f;
	FVector HeroStart = FVector::ZeroVector;
	int32 WorkersBefore = 0;
	bool bKeyHeld = false;

	// Host bookkeeping.
	int32 MaxPlayersSeen = 0;
	bool bSawClientTownHall = false;
	float ClientGoneAt = -1.f;

	/** Seconds a step may take before it fails. */
	float StepTimeout = 20.f;
};

/** Spawns AHeroNetCheckBot locally (host and client) when the game starts with -HeroNetCheck. */
UCLASS()
class HERORTS_API UHeroNetCheckSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
