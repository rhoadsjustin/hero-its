#include "Buildings/BuildingPlacementRules.h"

#include "Buildings/HeroBarracks.h"
#include "Buildings/HeroBuilding.h"
#include "Buildings/HeroTower.h"
#include "Buildings/HeroTownHall.h"
#include "Engine/World.h"
#include "Game/HeroRTSGameState.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/Pawn.h"
#include "HeroRTS.h"

UBuildingPlacementSettings::UBuildingPlacementSettings()
{
	// Code fallback; Config/DefaultGame.ini may replace the list.
	BuildableClasses.Add(TSoftClassPtr<AHeroBuilding>(FSoftObjectPath(AHeroTownHall::StaticClass())));
	BuildableClasses.Add(TSoftClassPtr<AHeroBuilding>(FSoftObjectPath(AHeroBarracks::StaticClass())));
	BuildableClasses.Add(TSoftClassPtr<AHeroBuilding>(FSoftObjectPath(AHeroTower::StaticClass())));
}

namespace HeroBuildingPlacement
{
	static const UBuildingPlacementSettings& Settings()
	{
		return *GetDefault<UBuildingPlacementSettings>();
	}

	FVector SnapToGrid(const FVector& Location)
	{
		const float Grid = Settings().GridSize;
		if (Grid <= 0.f)
		{
			return Location;
		}
		return FVector(FMath::GridSnap(Location.X, Grid), FMath::GridSnap(Location.Y, Grid), Location.Z);
	}

	float SnapYaw(float Yaw)
	{
		return FRotator::NormalizeAxis(FMath::GridSnap(Yaw, 90.f));
	}

	/** Traces down at XY. Fails on no ground, or when the "ground" is a building or a pawn. */
	static bool TraceGround(const UWorld* World, const FVector& XY, float AroundZ, FVector& OutGround)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(HeroBuildingGround), false);
		const FVector Start(XY.X, XY.Y, AroundZ + 2000.f);
		const FVector End(XY.X, XY.Y, AroundZ - 2000.f);
		if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
		{
			return false;
		}
		const AActor* HitActor = Hit.GetActor();
		if (HitActor && (HitActor->IsA<AHeroBuilding>() || HitActor->IsA<APawn>()))
		{
			return false;
		}
		OutGround = Hit.ImpactPoint;
		return true;
	}

	static EBuildingPlaceResult CheckGroundAndSpace(const UWorld* World, const FVector& Extent,
		const FVector& GroundLocation, float Yaw, FVector& OutGround)
	{
		FVector Centre;
		if (!TraceGround(World, GroundLocation, GroundLocation.Z, Centre))
		{
			return EBuildingPlaceResult::BadGround;
		}

		// Corners must be roughly level with the centre.
		const FQuat Rotation(FRotator(0.f, Yaw, 0.f));
		const FVector2D Signs[] = { {1, 1}, {1, -1}, {-1, 1}, {-1, -1} };
		for (const FVector2D& Sign : Signs)
		{
			const FVector Corner = Centre + Rotation.RotateVector(FVector(Extent.X * Sign.X, Extent.Y * Sign.Y, 0.f));
			FVector CornerGround;
			if (!TraceGround(World, Corner, Centre.Z, CornerGround)
				|| FMath::Abs(CornerGround.Z - Centre.Z) > Settings().MaxGroundStep)
			{
				return EBuildingPlaceResult::BadGround;
			}
		}

		// The footprint box, lifted off the ground so the ground itself does not count.
		const float Lift = Settings().MaxGroundStep + 10.f;
		const FVector BoxExtent(Extent.X - 5.f, Extent.Y - 5.f, FMath::Max(10.f, Extent.Z - Lift * 0.5f));
		const FVector BoxCentre = Centre + FVector(0.f, 0.f, Lift + BoxExtent.Z);

		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_WorldStatic);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		Objects.AddObjectTypesToQuery(ECC_Pawn);
		Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
		Objects.AddObjectTypesToQuery(ECC_Destructible);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(HeroBuildingSpace), false);

		if (World->OverlapAnyTestByObjectType(BoxCentre, Rotation, Objects, FCollisionShape::MakeBox(BoxExtent), Params))
		{
			return EBuildingPlaceResult::Blocked;
		}

		OutGround = Centre;
		return EBuildingPlaceResult::Ok;
	}

	EBuildingPlaceResult CanPlace(const UWorld* World, const AHeroRTSPlayerState* Player,
		TSubclassOf<AHeroBuilding> BuildingClass, const FVector& GroundLocation, float Yaw, FVector* OutGround)
	{
		if (!World || !Player)
		{
			return EBuildingPlaceResult::NotAllowed;
		}
		if (!BuildingClass || BuildingClass->HasAnyClassFlags(CLASS_Abstract))
		{
			return EBuildingPlaceResult::InvalidClass;
		}

		const uint8 Team = Player->GetTeamId();
		const bool bIsTownHall = BuildingClass->IsChildOf<AHeroTownHall>();
		const bool bHasTownHall = AHeroTownHall::FindTownHallForTeam(World, Team) != nullptr;
		if (bIsTownHall && bHasTownHall && Settings().bOneTownHallPerTeam)
		{
			return EBuildingPlaceResult::TownHallLimit;
		}
		if (bIsTownHall && !bHasTownHall)
		{
			const AHeroRTSGameState* GS = World->GetGameState<AHeroRTSGameState>();
			if (GS && GS->IsTownHallLost(Team))
			{
				return EBuildingPlaceResult::TownHallLost;
			}
		}
		if (!bIsTownHall && !bHasTownHall && Settings().bRequireTownHall)
		{
			return EBuildingPlaceResult::NeedsTownHall;
		}
		if (!Player->CanAfford(AHeroBuilding::GetCostOf(BuildingClass)))
		{
			return EBuildingPlaceResult::CannotAfford;
		}

		FVector Ground;
		const EBuildingPlaceResult Space = CheckGroundAndSpace(World,
			AHeroBuilding::GetFootprintOf(BuildingClass), SnapToGrid(GroundLocation), SnapYaw(Yaw), Ground);
		if (Space == EBuildingPlaceResult::Ok && OutGround)
		{
			*OutGround = Ground;
		}
		return Space;
	}

	AHeroBuilding* Place(UWorld* World, AHeroRTSPlayerState* Player,
		TSubclassOf<AHeroBuilding> BuildingClass, const FVector& GroundLocation, float Yaw,
		EBuildingPlaceResult& OutResult)
	{
		if (!Player || !Player->HasAuthority())
		{
			OutResult = EBuildingPlaceResult::NotAllowed;
			return nullptr;
		}

		FVector Ground;
		OutResult = CanPlace(World, Player, BuildingClass, GroundLocation, Yaw, &Ground);
		if (OutResult != EBuildingPlaceResult::Ok)
		{
			return nullptr;
		}

		const FResourceAmount Cost = AHeroBuilding::GetCostOf(BuildingClass);
		if (!Player->TrySpend(Cost))
		{
			OutResult = EBuildingPlaceResult::CannotAfford;
			return nullptr;
		}

		const FVector Extent = AHeroBuilding::GetFootprintOf(BuildingClass);
		const FTransform Transform(FRotator(0.f, SnapYaw(Yaw), 0.f), Ground + FVector(0.f, 0.f, Extent.Z));
		AHeroBuilding* Building = World->SpawnActorDeferred<AHeroBuilding>(BuildingClass, Transform,
			Player->GetOwningController(), nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Building)
		{
			Player->AddResources(Cost);
			OutResult = EBuildingPlaceResult::NotAllowed;
			return nullptr;
		}
		Building->SetOwningPlayer(Player);
		Building->FinishSpawning(Transform);

		UE_LOG(LogHeroRTS, Log, TEXT("%s placed %s at %s"), *Player->GetPlayerName(), *Building->GetName(),
			*Transform.GetLocation().ToCompactString());
		return Building;
	}

	const TCHAR* ResultToString(EBuildingPlaceResult Result)
	{
		switch (Result)
		{
		case EBuildingPlaceResult::Ok:            return TEXT("Ok");
		case EBuildingPlaceResult::InvalidClass:  return TEXT("Not a building");
		case EBuildingPlaceResult::TownHallLimit: return TEXT("Only one town hall");
		case EBuildingPlaceResult::NeedsTownHall: return TEXT("Needs a town hall");
		case EBuildingPlaceResult::CannotAfford:  return TEXT("Not enough wood or stone");
		case EBuildingPlaceResult::BadGround:     return TEXT("Ground too uneven");
		case EBuildingPlaceResult::Blocked:       return TEXT("Something is in the way");
		case EBuildingPlaceResult::TownHallLost:  return TEXT("A razed town hall can't be rebuilt");
		default:                                  return TEXT("Not allowed");
		}
	}
}
