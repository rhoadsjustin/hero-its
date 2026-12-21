#include "Art/HeroMapShowcase.h"

#include "Buildings/HeroBarracks.h"
#include "Buildings/HeroTower.h"
#include "Buildings/HeroTownHall.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Economy/HeroWorker.h"
#include "Economy/ResourceNode.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HeroRTS.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "Units/HeroUnit.h"

bool UHeroMapShowcase::ShouldCreateSubsystem(UObject* Outer) const
{
	return FParse::Param(FCommandLine::Get(), TEXT("HeroMapShowcase")) && Super::ShouldCreateSubsystem(Outer);
}

void UHeroMapShowcase::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.IsGameWorld())
	{
		FTimerHandle Handle;
		InWorld.GetTimerManager().SetTimer(Handle, this, &UHeroMapShowcase::Setup, 0.5f, false);
	}
}

FVector UHeroMapShowcase::Ground(float X, float Y) const
{
	const FVector At(X * 100.f, Y * 100.f, 0.f);
	FHitResult Hit;
	return GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 3000), At - FVector(0, 0, 3000), ECC_WorldStatic) ? Hit.ImpactPoint : At;
}

void UHeroMapShowcase::Setup()
{
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto Build = [&](TSubclassOf<AHeroBuilding> Class, float X, float Y)
	{
		const FVector Extent = AHeroBuilding::GetFootprintOf(Class);
		if (AHeroBuilding* Building = World->SpawnActor<AHeroBuilding>(Class, Ground(X, Y) + FVector(0, 0, Extent.Z), FRotator::ZeroRotator, Params))
		{
			Building->SetTeamId(0);
		}
	};
	Build(AHeroTownHall::StaticClass(), -89.f, 0.f);
	Build(AHeroBarracks::StaticClass(), -83.f, 13.f);
	Build(AHeroTower::StaticClass(), -72.f, -12.f);
	for (int32 i = 0; i < 6; ++i)
	{
		if (AHeroUnit* Unit = World->SpawnActor<AHeroUnit>(AHeroUnit::StaticClass(), Ground(-72.f + (i / 3) * 1.8f, 4.f + (i % 3) * 1.6f) + FVector(0, 0, 95), FRotator::ZeroRotator, Params))
		{
			Unit->SetTeamId(0);
		}
	}
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector At = Ground(-97.f, -6.f + i * 4.f);
		AHeroWorker* Worker = World->SpawnActor<AHeroWorker>(AHeroWorker::StaticClass(), At + FVector(0, 0, 75), FRotator::ZeroRotator, Params);
		if (Worker)
		{
			Worker->OrderGather(AResourceNode::FindNearest(World, At, EHeroResource::Wood, false, 5000.f));
		}
	}
	Camera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params);
	Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		PC->SetViewTarget(Camera);
		if (PC->GetHUD())
		{
			PC->GetHUD()->bShowHUD = false;
		}
	}

	// Metres from the map's centre.
	auto Add = [this](const TCHAR* Name, FVector From, FVector LookAt, float Fov, bool bFog = true)
	{
		Shots.Add({ Name, From * 100.f, LookAt * 100.f, Fov, bFog });
	};
	Add(TEXT("01_whole_map"), FVector(-1.f, 0.f, 330.f), FVector(0.f, 0.f, 0.f), 62.f, false);
	Add(TEXT("02_hold"), FVector(-58.f, -30.f, 20.f), FVector(-87.f, 0.f, 2.f), 65.f);
	Add(TEXT("03_hero_view_from_hold"), FVector(-76.f, 2.f, 3.4f), FVector(-30.f, 6.f, 1.5f), 90.f);
	Add(TEXT("04_shrine"), FVector(-47.f, -7.f, 4.5f), FVector(-33.f, 0.f, 1.2f), 65.f);
	Add(TEXT("05_old_ring"), FVector(-21.f, -13.f, 9.f), FVector(0.f, 0.f, 2.5f), 65.f);
	Add(TEXT("06_ruin"), FVector(66.f, -9.f, 7.f), FVector(84.f, 0.f, 1.5f), 65.f);
	Add(TEXT("07_war_road"), FVector(-68.f, 8.f, 9.f), FVector(-20.f, 35.f, 0.f), 70.f);
	const float Down = FMath::DegreesToRadians(60.f);
	Add(TEXT("08_command_22m"), FVector(-85.f - 22.f * FMath::Cos(Down), 5.f, 22.f * FMath::Sin(Down)), FVector(-85.f, 5.f, 0.f), 55.f);
	Add(TEXT("09_command_50m"), FVector(-85.f - 50.f * FMath::Cos(Down), 0.f, 50.f * FMath::Sin(Down)), FVector(-85.f, 0.f, 0.f), 55.f);

	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, this, &UHeroMapShowcase::TakeNext, 1.5f, true);
}

void UHeroMapShowcase::TakeNext()
{
	if (NextShot > 0)
	{
		// The camera has been in place since the last call, so this frame is settled.
		const FString File = FPaths::ScreenShotDir() / TEXT("HeroMap") / Shots[NextShot - 1].Name + TEXT(".png");
		FScreenshotRequest::RequestScreenshot(File, false, false);
		UE_LOG(LogHeroRTS, Display, TEXT("MAPSHOW| %s"), *File);
	}
	if (NextShot >= Shots.Num())
	{
		GetWorld()->GetTimerManager().ClearAllTimersForObject(this);
		FTimerHandle Handle;
		GetWorld()->GetTimerManager().SetTimer(Handle, []() { FPlatformMisc::RequestExit(false); }, 1.f, false);
		return;
	}
	// Move on the next tick, once the pending screenshot has been taken.
	FTimerHandle Handle;
	GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, Shot = Shots[NextShot]]()
	{
		GEngine->Exec(GetWorld(), Shot.bFog ? TEXT("showflag.fog 1") : TEXT("showflag.fog 0"));
		Camera->SetActorLocationAndRotation(Shot.From, (Shot.LookAt - Shot.From).Rotation());
		Camera->GetCameraComponent()->SetFieldOfView(Shot.Fov);
	}), 0.4f, false);
	++NextShot;
}
