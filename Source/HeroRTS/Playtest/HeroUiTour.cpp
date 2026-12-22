#include "Playtest/HeroUiTour.h"

#include "Abilities/WarlordAbilities.h"
#include "Buildings/HeroBarracks.h"
#include "Buildings/HeroTower.h"
#include "Buildings/HeroTownHall.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/HeroRTSPlayerState.h"
#include "Hero/HeroCharacter.h"
#include "HeroRTS.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Player/HeroPlayerController.h"
#include "Progression/ProgressionStandIns.h"
#include "UI/HeroMenuComponent.h"
#include "Units/ArmyCommandComponent.h"
#include "Units/ArmySubsystem.h"
#include "Units/HeroUnit.h"
#include "UnrealClient.h"

bool UHeroUiTour::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	return FParse::Param(FCommandLine::Get(), TEXT("HeroUiTour")) && Super::ShouldCreateSubsystem(Outer);
#endif
}

void UHeroUiTour::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.IsGameWorld())
	{
		Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::OnTicker));
	}
}

void UHeroUiTour::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	Super::Deinitialize();
}

bool UHeroUiTour::OnTicker(float DeltaSeconds)
{
	Wait -= DeltaSeconds;
	if (Wait > 0.f)
	{
		return true;
	}
	Wait = RunStep(NextStep++);
	if (Wait < 0.f)
	{
		UE_LOG(LogHeroRTS, Display, TEXT("UITOUR| done"));
		FPlatformMisc::RequestExit(false);
		return false;
	}
	return true;
}

void UHeroUiTour::Shot(const TCHAR* Name) const
{
	const FString File = FPaths::ScreenShotDir() / TEXT("HeroUi") / Name + TEXT(".png");
	FScreenshotRequest::RequestScreenshot(File, /*bShowUI*/ false, /*bAddFilenameSuffix*/ false);
	UE_LOG(LogHeroRTS, Display, TEXT("UITOUR| shot %s"), Name);
}

void UHeroUiTour::SetUpBattle(AHeroPlayerController* PC)
{
	UWorld* World = GetWorld();
	AHeroRTSPlayerState* PS = PC->GetPlayerState<AHeroRTSPlayerState>();
	APawn* Hero = PC->GetPawn();
	if (!PS || !Hero)
	{
		return;
	}
	PS->AddResources(FResourceAmount(300, 260));
	const FVector Feet = Hero->GetActorLocation() - FVector(0.f, 0.f, Hero->GetSimpleCollisionHalfHeight());
	auto Build = [&](TSubclassOf<AHeroBuilding> Class, const FVector& Offset)
	{
		const FTransform At(Feet + Offset + FVector(0.f, 0.f, AHeroBuilding::GetFootprintOf(Class).Z));
		AHeroBuilding* Building = World->SpawnActorDeferred<AHeroBuilding>(Class, At, PC, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Building->SetOwningPlayer(PS);
		Building->FinishSpawning(At);
	};
	Build(AHeroTownHall::StaticClass(), FVector(-900.f, -900.f, 0.f));
	Build(AHeroBarracks::StaticClass(), FVector(-900.f, 700.f, 0.f));
	Build(AHeroTower::StaticClass(), FVector(100.f, 900.f, 0.f));

	UArmySubsystem* Army = World->GetSubsystem<UArmySubsystem>();
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Army->SpawnUnitFor(PS, AHeroUnit::StaticClass(), FTransform(Feet + FVector(250.f, -450.f + Index * 130.f, 100.f)));
	}
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Army->SpawnUnitForTeam(1, AHeroUnit::StaticClass(), FTransform(FRotator(0.f, 180.f, 0.f), Feet + FVector(520.f, -300.f + Index * 260.f, 100.f)));
	}
}

float UHeroUiTour::RunStep(int32 Step)
{
	AHeroPlayerController* PC = Cast<AHeroPlayerController>(GetWorld()->GetFirstPlayerController());
	AHeroCharacter* Hero = PC ? PC->GetPawn<AHeroCharacter>() : nullptr;
	if (!PC)
	{
		return -1.f;
	}
	switch (Step)
	{
	case 0:
		// Prompts follow the last device used. The pictures show the pad unless -HeroUiTourKeys is given.
		if (!FParse::Param(FCommandLine::Get(), TEXT("HeroUiTourKeys")))
		{
			for (const EInputEvent Event : { IE_Pressed, IE_Released })
			{
				FInputKeyEventArgs Args = FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_RightThumbstick, Event, Event == IE_Pressed ? 1.f : 0.f);
				PC->InputKey(Args);
			}
		}
		Shot(TEXT("01_start"));
		return 0.5f;
	case 1:
		PC->GetMenu()->SelectAndConfirm(EHeroMenuItem::Controls);
		return 0.5f;
	case 2:
		Shot(TEXT("02_controls"));
		return 0.5f;
	case 3:
		PC->GetMenu()->SelectAndConfirm(EHeroMenuItem::Back);
		return 0.5f;
	case 4:
		PC->GetMenu()->SelectAndConfirm(EHeroMenuItem::StartMatch);
		return 1.f;
	case 5:
		Shot(TEXT("03_first_moment"));
		return 0.5f;
	case 6:
		SetUpBattle(PC);
		return 1.2f;
	case 7:
		Hero->SetActorRotation(FRotator::ZeroRotator);
		PC->SetControlRotation(FRotator(-12.f, 0.f, 0.f));
		Hero->PressAbilityInput(EWarlordAbilityInput::ShieldBash);
		return 0.6f;
	case 8:
		Hero->TakeDamage(260.f, FDamageEvent(), nullptr, nullptr);
		Hero->PressAbilityInput(EWarlordAbilityInput::Attack);
		return 0.34f;
	case 9:
		Shot(TEXT("04_fight"));
		return 0.5f;
	case 10:
		PC->GetPlayerState<AHeroRTSPlayerState>()->SetViewMode(EHeroViewMode::Command);
		return 1.f;
	case 11:
		Shot(TEXT("05_command_view"));
		return 0.5f;
	case 12:
		PC->GetArmyCommand()->SelectWholeArmy();
		for (TActorIterator<AHeroTownHall> It(GetWorld()); It; ++It)
		{
			It->TakeDamage(700.f, FDamageEvent(), nullptr, nullptr);
		}
		return 0.5f;
	case 13:
		Shot(TEXT("06_command_selected"));
		return 0.5f;
	case 14:
		PC->ServerRequestPause(true);
		return 0.5f;
	case 15:
		Shot(TEXT("07_pause"));
		return 0.5f;
	case 16:
		PC->GetMenu()->SelectAndConfirm(EHeroMenuItem::Resume);
		PC->GetPlayerState<AHeroRTSPlayerState>()->SetViewMode(EHeroViewMode::ThirdPerson);
		for (TActorIterator<AEnemyHeroStandIn> It(GetWorld()); Hero && It; ++It)
		{
			// Face to face with the enemy hero, their town hall behind him.
			Hero->TeleportTo(It->GetActorLocation() - FVector(330.f, 40.f, 0.f), FRotator::ZeroRotator, false, true);
			PC->SetControlRotation(FRotator(-10.f, 0.f, 0.f));
		}
		return 1.f;
	case 17:
		Shot(TEXT("08_enemy_base"));
		return 0.5f;
	case 18:
		for (TActorIterator<AEnemyTownHallStandIn> It(GetWorld()); It; ++It)
		{
			It->TakeDamage(1000000.f, FDamageEvent(), PC, nullptr);
		}
		return 0.4f;
	case 19:
		Shot(TEXT("09_town_hall_falls"));
		return 0.5f;
	case 20:
		for (TActorIterator<AEnemyHeroStandIn> It(GetWorld()); It; ++It)
		{
			It->TakeDamage(1000000.f, FDamageEvent(), PC, nullptr);
		}
		return 0.7f;
	case 21:
		Shot(TEXT("10_victory"));
		return 1.f;
	default:
		return -1.f;
	}
}
