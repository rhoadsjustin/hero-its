#include "Art/HeroArtShowcase.h"

#include "Art/HeroCharacterArtComponent.h"
#include "Buildings/HeroBarracks.h"
#include "Buildings/HeroBuilding.h"
#include "Buildings/HeroTower.h"
#include "Buildings/HeroTownHall.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Economy/HeroWorker.h"
#include "Economy/ResourceNode.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Gear/GearCache.h"
#include "Gear/HeroGear.h"
#include "Hero/HeroCharacter.h"
#include "HeroRTS.h"
#include "HighResScreenshot.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "Units/HeroUnit.h"

namespace
{
	void Tint(AActor* Actor, const FLinearColor& Color)
	{
		TArray<UMeshComponent*> Meshes;
		Actor->GetComponents(Meshes);
		for (UMeshComponent* Mesh : Meshes)
		{
			UHeroCharacterArtComponent::ApplyTeamColor(Mesh, Color);
		}
	}
}

bool UHeroArtShowcase::ShouldCreateSubsystem(UObject* Outer) const
{
	return FParse::Param(FCommandLine::Get(), TEXT("HeroArtShowcase")) && Super::ShouldCreateSubsystem(Outer);
}

void UHeroArtShowcase::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.IsGameWorld())
	{
		At(0.5f, [this]() { Setup(); });
	}
}

void UHeroArtShowcase::At(float Seconds, TFunction<void()> Step)
{
	FTimerHandle Handle;
	GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda(MoveTemp(Step)), Seconds, false);
}

FVector UHeroArtShowcase::Ground(const FVector& Point) const
{
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Point + FVector(0, 0, 3000), Point - FVector(0, 0, 3000), ECC_WorldStatic))
	{
		return Hit.ImpactPoint;
	}
	return Point;
}

void UHeroArtShowcase::Shot(const FString& Name, const FVector& From, const FVector& LookAt, float Fov)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!Camera || !PC)
	{
		return;
	}
	Camera->SetActorLocationAndRotation(Base + From, (LookAt - From).Rotation());
	Camera->GetCameraComponent()->SetFieldOfView(Fov);
	PC->SetViewTarget(Camera);
	// Let a frame render from the new spot before capturing.
	At(0.34f, [Name]()
	{
		const FString File = FPaths::ScreenShotDir() / TEXT("HeroArt") / Name + TEXT(".png");
		FScreenshotRequest::RequestScreenshot(File, false, false);
		UE_LOG(LogHeroRTS, Display, TEXT("ARTSHOW| shot %s"), *File);
	});
}

void UHeroArtShowcase::Setup()
{
	UWorld* World = GetWorld();
	FVector Start = FVector::ZeroVector;
	if (TActorIterator<APlayerStart> It(World); It)
	{
		Start = It->GetActorLocation();
	}
	// Off to the side of the player start, away from the enemy stand-ins (they are at +X).
	Base = Ground(Start + FVector(0.f, -4500.f, 0.f));
	UE_LOG(LogHeroRTS, Display, TEXT("ARTSHOW| stage at %s"), *Base.ToString());

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// A grass-coloured floor so the stage does not depend on the map.
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(Base + FVector(500.f, 0.f, -4.f), FRotator::ZeroRotator, Params);
		Floor->SetMobility(EComponentMobility::Movable);
		Floor->GetStaticMeshComponent()->SetStaticMesh(Cube);
		Floor->SetActorScale3D(FVector(80.f, 80.f, 0.08f));
		if (UMaterialInterface* Shape = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			UMaterialInstanceDynamic* Grass = UMaterialInstanceDynamic::Create(Shape, Floor);
			Grass->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.09f, 0.16f, 0.05f));
			Floor->GetStaticMeshComponent()->SetMaterial(0, Grass);
		}
	}

	// Buildings behind the line, doors toward the camera (-X).
	auto Building = [&](TSubclassOf<AHeroBuilding> Class, const FVector& Offset)
	{
		const FVector Extent = AHeroBuilding::GetFootprintOf(Class);
		AHeroBuilding* B = World->SpawnActor<AHeroBuilding>(Class, Base + Offset + FVector(0, 0, Extent.Z), FRotator(0, 180, 0), Params);
		if (B)
		{
			B->SetTeamId(0);
		}
		return B;
	};
	Building(AHeroTownHall::StaticClass(), FVector(1900.f, 0.f, 0.f));
	AHeroBuilding* Barracks = Building(AHeroBarracks::StaticClass(), FVector(1700.f, 1500.f, 0.f));
	Building(AHeroTower::StaticClass(), FVector(1300.f, -1300.f, 0.f));

	// Line-up, facing the camera: three Warlords (Age 1, 2, 3), two soldiers, two workers.
	const FRotator FaceCamera(0.f, 180.f, 0.f);
	const float HeroY[] = {-330.f, -190.f, -50.f};
	for (int32 Index = 0; Index < 3; ++Index)
	{
		AHeroCharacter* Hero = World->SpawnActor<AHeroCharacter>(AHeroCharacter::StaticClass(), Base + FVector(0.f, HeroY[Index], 100.f), FaceCamera, Params);
		if (!Hero)
		{
			continue;
		}
		Heroes.Add(Hero);
		// Each age's armour and weapon: Age 1 iron, Age 2 steel, Age 3 plate and the warhammer.
		Hero->ApplyWeaponForAge(Index == 0 ? EFactionAge::Age1 : Index == 1 ? EFactionAge::Age2 : EFactionAge::Age3);
	}
	for (int32 Index = 0; Index < 2; ++Index)
	{
		AHeroUnit* Unit = World->SpawnActor<AHeroUnit>(AHeroUnit::StaticClass(), Base + FVector(0.f, 90.f + Index * 120.f, 95.f), FaceCamera, Params);
		if (Unit)
		{
			// One Age 1 soldier for blue, one Age 2 soldier for red.
			Unit->SetTeamId(Index == 0 ? 0 : 1);
			if (UHeroCharacterArtComponent* Art = Unit->FindComponentByClass<UHeroCharacterArtComponent>())
			{
				Art->bFollowOwnerAge = false;
				Art->SetAge(Index == 0 ? EFactionAge::Age1 : EFactionAge::Age2);
			}
			Soldiers.Add(Unit);
		}
	}
	AResourceNode* Tree = World->SpawnActor<AResourceNode>(AResourceNode::StaticClass(), Base + FVector(700.f, -700.f, 50.f), FRotator::ZeroRotator, Params);
	for (int32 Index = 0; Index < 2; ++Index)
	{
		AHeroWorker* Worker = World->SpawnActor<AHeroWorker>(AHeroWorker::StaticClass(), Base + FVector(Index * 250.f, 380.f + Index * 30.f, 75.f), FaceCamera, Params);
		if (Worker && Index == 1 && Tree)
		{
			Worker->OrderGather(Tree);
		}
	}

	// Hero gear: each piece over an open chest, and a hard spot with its guards, off to one side.
	const FRotator Away(0.f, 180.f, 0.f);
	for (int32 Index = 0; Index < HeroGear::Num; ++Index)
	{
		if (AGearCache* Chest = World->SpawnActor<AGearCache>(AGearCache::StaticClass(), Base + FVector(-1600.f, 1000.f + Index * 170.f, 0.f), Away, Params))
		{
			Chest->Setup(static_cast<EHeroGear>(Index), /*bHard*/ false, /*bGuarded*/ false);
		}
	}
	if (AGearCache* Chest = World->SpawnActor<AGearCache>(AGearCache::StaticClass(), Base + FVector(-1600.f, 2800.f, 0.f), Away, Params))
	{
		Chest->Setup(EHeroGear::RuneWhetstone, /*bHard*/ true);
	}

	Camera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Base, FRotator::ZeroRotator, Params);

	// Script, in game seconds from now.
	At(1.0f, [this, Barracks]()
	{
		// The stage heroes have no player, so give them colours by hand: two blue, one red.
		for (int32 Index = 0; Index < Heroes.Num(); ++Index)
		{
			Tint(Heroes[Index], UHeroCharacterArtComponent::TeamColor(Index == 2 ? 1 : 0));
		}
		if (Barracks)
		{
			Tint(Barracks, UHeroCharacterArtComponent::TeamColor(1));
		}
	});
	At(1.5f, [this]() { Shot(TEXT("01_lineup"), FVector(-760.f, 0.f, 190.f), FVector(0.f, 0.f, 110.f), 50.f); });
	At(2.5f, [this]() { Shot(TEXT("02_warlord_age1"), FVector(-380.f, -230.f, 215.f), FVector(0.f, -330.f, 160.f), 40.f); });
	At(3.5f, [this]() { Shot(TEXT("03_warlord_age2_age3"), FVector(-430.f, -40.f, 215.f), FVector(0.f, -120.f, 155.f), 45.f); });
	At(4.4f, [this]()
	{
		auto Play = [](AActor* Actor, EHeroArtAction Action)
		{
			if (UHeroCharacterArtComponent* Art = Actor ? Actor->FindComponentByClass<UHeroCharacterArtComponent>() : nullptr)
			{
				Art->PlayAction(Action);
			}
		};
		Play(Heroes.IsValidIndex(0) ? Heroes[0].Get() : nullptr, EHeroArtAction::Bash);
		Play(Heroes.IsValidIndex(1) ? Heroes[1].Get() : nullptr, EHeroArtAction::WarCry);
		Play(Heroes.IsValidIndex(2) ? Heroes[2].Get() : nullptr, EHeroArtAction::Attack);
		Play(Soldiers.IsValidIndex(0) ? Soldiers[0].Get() : nullptr, EHeroArtAction::Attack);
	});
	// Shot() captures 0.34 s later: strike frames of Attack (0.4-0.53 s) and Bash (0.3-0.4 s).
	At(4.42f, [this]() { Shot(TEXT("04_actions"), FVector(-620.f, -60.f, 170.f), FVector(0.f, -60.f, 110.f), 50.f); });
	At(5.5f, [this]()
	{
		for (AHeroUnit* Unit : Soldiers)
		{
			Unit->OrderMove(Base + FVector(-150.f, 900.f, 0.f));
		}
	});
	At(6.3f, [this]() { Shot(TEXT("05_walk"), FVector(-700.f, 300.f, 150.f), FVector(0.f, 500.f, 90.f), 45.f); });
	At(7.5f, [this]() { Shot(TEXT("06_buildings"), FVector(-1500.f, -2600.f, 900.f), FVector(1600.f, 150.f, 300.f), 55.f); });
	At(8.5f, [this]() { Shot(TEXT("07_command_view"), FVector(-1500.f, -300.f, 2600.f), FVector(900.f, 0.f, 0.f), 60.f); });
	// The style guide's readability checks: the default command camera (22 m out, 60 degrees down,
	// 55 degree FOV) and the zoomed-out one (50 m), aimed at the line-up. A second apart, so the
	// first capture lands before the camera moves.
	At(8.9f, [this]() { Shot(TEXT("10_command_22m"), FVector(-1100.f, 0.f, 110.f + 1905.f), FVector(0.f, 0.f, 110.f), 55.f); });
	At(9.9f, [this]() { Shot(TEXT("11_command_50m"), FVector(-2500.f, 0.f, 110.f + 4330.f), FVector(0.f, 0.f, 110.f), 55.f); });
	At(10.7f, [this]()
	{
		if (Soldiers.IsValidIndex(1))
		{
			Soldiers[1]->TakeDamage(100000.f, FDamageEvent(), nullptr, nullptr);
		}
	});
	At(11.6f, [this]() { Shot(TEXT("08_fallen_soldier"), FVector(-650.f, 450.f, 320.f), FVector(-150.f, 900.f, 40.f), 50.f); });
	At(13.0f, [this]() { Shot(TEXT("09_worker_gathering"), FVector(250.f, -250.f, 260.f), FVector(700.f, -700.f, 80.f), 55.f); });
	At(14.2f, [this]() { Shot(TEXT("12_gear"), FVector(-2500.f, 1425.f, 330.f), FVector(-1600.f, 1425.f, 110.f), 62.f); });
	At(15.4f, [this]() { Shot(TEXT("13_gear_guards"), FVector(-2500.f, 2600.f, 330.f), FVector(-1700.f, 2800.f, 90.f), 60.f); });
	At(16.9f, []()
	{
		UE_LOG(LogHeroRTS, Display, TEXT("ARTSHOW| done"));
		FPlatformMisc::RequestExit(false);
	});
}
