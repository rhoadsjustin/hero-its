#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/HeroRTSTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "HeroPlaytestBot.generated.h"

class AHeroBarracks;
class AHeroCharacter;
class AHeroPlayerController;
class AHeroRTSPlayerState;
class AHeroTownHall;
class AHeroUnit;
class AHeroWorker;
class AProgressionStandIn;
class AEnemyCommander;
class ACameraActor;
class UBuildingPlacementComponent;

/**
 * Development only. A scripted player that plays a whole milestone 1 match on its own, so the
 * game can be play-tested headless (no GPU, no display) in the cloud:
 *
 *   UnrealEditor-Cmd HeroRTS.uproject -game -nullrhi -HeroPlaytest -benchmark -fps=30
 *
 * It presses the real keys where the game has a binding (Tab, T, V, U, left click, Q, F) and calls
 * the same functions a click ends in where it needs a cursor position (placing buildings, ordering
 * units). Anything the game cannot do yet is done directly and logged as SCAFFOLD, so the report
 * can tell the two apart.
 *
 * Every line it writes starts with "PLAYTEST|" for scripts/cloud/playtest.sh to collect.
 */
UCLASS(NotPlaceable, Transient)
class HERORTS_API AHeroPlaytestBot : public AActor
{
	GENERATED_BODY()

public:
	AHeroPlaytestBot();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

	enum class EStep : uint8
	{
		Setup,
		Playing,
		Done
	};

	// --- Setup scaffolding ---
	void SetupScenario();
	void EnsureGround();

	// --- Decisions (a few times a second) ---
	void Think();
	void ThinkEconomy();
	void ThinkCommandView();
	void ThinkHeroGoal();
	void ThinkTests();
	void Snapshot();
	void CheckWin();
	void Finish(const TCHAR* Result);

	// --- Every frame ---
	void DriveHero(float DeltaSeconds);
	/** Where to walk next to reach Goal, going round buildings and rocks as a player would. */
	FVector NextStepTowards(const AHeroCharacter* Hero, const AActor* Goal);
	/** Reports whether the navmesh joins the two bases, once it has had time to build. */
	void TickNavCheck();
	/** Reports any building or resource whose inside counts as walkable ground. */
	void CheckSolidsBlockNav();

	TWeakObjectPtr<const AActor> StepGoal;
	FVector StepPoint = FVector::ZeroVector;
	float StepTime = -100.f;
	bool bNavChecked = false;
	bool bSolidsChecked = false;
	void PumpKeys();

	// --- Helpers ---
	void PressKey(const FKey& Key);
	bool TryPlace(int32 Index, const TCHAR* Name, const FVector& Preferred);
	bool WantsCommandView() const;
	AHeroCharacter* GetHero() const;
	AProgressionStandIn* FindNearestAliveDummy() const;
	AHeroUnit* FindNearestEnemyUnit(const FVector& Around, float Radius) const;
	bool WantsWorker() const;
	bool WantsAge() const;
	int32 CountMine(UClass* Class) const;
	void Event(const TCHAR* Name, const FString& Details = FString());
	void TakeShot(const TCHAR* Label);
	void TickOverviewShot();
	float Now() const;

	EStep Step = EStep::Setup;
	float ThinkTimer = 0.f;
	float SnapshotTimer = 0.f;
	float StartTime = 0.f;
	float MaxMatchSeconds = 45.f * 60.f;

	UPROPERTY(Transient) TObjectPtr<AHeroPlayerController> PC;
	UPROPERTY(Transient) TObjectPtr<AHeroRTSPlayerState> PS;
	UPROPERTY(Transient) TObjectPtr<UBuildingPlacementComponent> Placement;
	UPROPERTY(Transient) TObjectPtr<AProgressionStandIn> EnemyTownHall;
	UPROPERTY(Transient) TObjectPtr<AProgressionStandIn> EnemyHero;
	UPROPERTY(Transient) TObjectPtr<AHeroTownHall> MyTownHall;
	UPROPERTY(Transient) TObjectPtr<AHeroBarracks> MyBarracks;
	UPROPERTY(Transient) TObjectPtr<AActor> HeroTarget;
	UPROPERTY(Transient) TObjectPtr<AActor> PendingArmyGoal;
	UPROPERTY(Transient) TObjectPtr<AActor> LastArmyGoal;
	UPROPERTY(Transient) TObjectPtr<AEnemyCommander> Commander;
	UPROPERTY(Transient) TArray<TObjectPtr<AHeroUnit>> Raiders;

	FVector StartLocation = FVector::ZeroVector;
	FVector EnemyBase = FVector::ZeroVector;

	// --- Gamepad mode (-HeroPlaytestGamepad): every command goes through pad buttons and the
	// left stick, the way a player on an Xbox controller would do it. ---
	enum class EPadPhase : uint8 { None, Pan, Open, Confirm, Verify, OrderSelect, OrderPan, OrderCheck };
	struct FPadJob
	{
		EPadPhase Phase = EPadPhase::None;
		int32 Index = INDEX_NONE;
		FString Name;
		FVector Target = FVector::ZeroVector;
		float Started = 0.f;
		float PhaseStart = 0.f;
		int32 CountBefore = 0;
	};
	bool bGamepad = false;
	FPadJob PadJob;
	/** Left stick value sent every frame while panning the reticle. */
	FVector2D PadStick = FVector2D::ZeroVector;
	bool bPadStickNonZero = false;
	bool bPadPanning = false;
	bool bPadArrived = false;
	float PadPanTolerance = 100.f;
	FVector PadPanTarget = FVector::ZeroVector;
	TArray<FVector> PadBadSpots;
	bool bPadPlaceGaveUp = false;
	int32 PadButtonPresses = 0;
	float LastPadPlaceStep = -1.f;
	int32 PadPlacements = 0;
	int32 PadOrders = 0;

	FKey PadFor(const FKey& Key) const;
	void SetPadPanTarget(const FVector& Target, float Tolerance);
	void PumpStick();
	bool TryPlaceWithPad(int32 Index, const TCHAR* Name, const FVector& Preferred);
	void ThinkPadOrder();
	void ResetPadJob();

	// Key presses waiting to be released next frame.
	TArray<FKey> HeldKeys;
	TArray<FKey> QueuedKeys;

	// Progress flags, so each milestone is reported once.
	bool bTownHallPlaced = false;
	bool bBarracksPlaced = false;
	bool bTowerPlaced = false;
	bool bAgeBought = false;
	/** Age 3 (warhammer) bought with U after Age 2. */
	bool bAge3Bought = false;
	bool bAssault = false;
	bool bTownHallRazed = false;
	bool bRaidSpawned = false;
	bool bRaidOver = false;
	bool bRespawnTestStarted = false;
	bool bRespawnTestDone = false;
	bool bWarCryUsed = false;
	bool bTabKeyWorks = false;

	/** Pause check: 0 not started, 1 P pressed, 2 paused (resume pressed), 3 done. */
	int32 PauseCheckStage = 0;
	int32 PausedFrames = 0;

	/** Presses P once early in the match and checks the game pauses and resumes. */
	void TickPauseCheck();

	/** Age 3 once Age 2 is in, affordable with some left over for soldiers. */
	bool WantsAge3() const;
	bool bTabChecked = false;
	int32 LastLevel = 1;
	int32 SwingsPressed = 0;
	int32 SwingsLanded = 0;
	int32 TrainPresses = 0;
	int32 UnitsTrained = 0;
	float RespawnTestDiedAt = -1.f;
	float CommandViewSince = -1.f;
	float LastSwingKeyTime = -10.f;
	float AssaultStartTime = -1.f;
	float StuckTimer = 0.f;
	FVector LastHeroLocation = FVector::ZeroVector;
	int32 StuckReports = 0;
	FVector ExpectedTabFrom = FVector::ZeroVector;
	float TabPressedAt = -1.f;
	bool bTabWanted = false;
	int32 TabRequests = 0;
	int32 TabFallbacks = 0;
	float EnemyTownHallHealthAtAssault = 0.f;
	TMap<FName, float> Milestones;
	TMap<int32, FString> RaiderTargets;
	bool bShots = false;
	float ShotEvery = 0.f;
	float ShotTimer = 0.f;
	int32 OverviewStep = 0;
	FString OverviewLabel;
	UPROPERTY(Transient) TObjectPtr<ACameraActor> OverviewCamera;
	UPROPERTY(Transient) TObjectPtr<AActor> SavedViewTarget;
	bool bClickCheckDone = false;
	float ClickCheckAt = -1.f;
	double ClickCheckSwingTime = 0.0;
	float WarCryPressedAt = -1.f;
	float BashPressedAt = -1.f;
	bool bBashSeen = false;
	int32 BashPresses = 0;
	int32 WorkerPresses = 0;
	float AgeKeyPressedAt = -1.f;
	int32 AgeKeyFailures = 0;
	FResourceAmount AgeCostBefore;
	float RaidStartTime = -1.f;

	// --- Gear chests ---
	/** Goes for the nearest chest between the respawn test and the assault. Null when there is none to take. */
	AActor* PickGearGoal();
	void ThinkGear();
	UPROPERTY(Transient) TObjectPtr<class AGearCache> GearChest;
	int32 GearHeld = 0;
	float GearStartTime = -1.f;
	bool bGearDone = false;
	bool bGearOpenSeen = false;
	/** -HeroPlaytestGearFirst: go for a chest as soon as the town hall stands (short gear-only runs). */
	bool bGearFirst = false;
};

/** Spawns the playtest bot when the game starts with -HeroPlaytest. */
UCLASS()
class HERORTS_API UHeroPlaytestSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
