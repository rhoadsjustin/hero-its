#include "Units/HeroNavigation.h"

#include "AbstractNavData.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "NavigationData.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"

namespace HeroNavigation
{
	namespace
	{
		// How far from the wanted point the navmesh may be, in cm.
		const FVector ProjectExtent(200.f, 200.f, 400.f);
	}

	bool HasNavMesh(const UWorld* World)
	{
		const UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
		const ANavigationData* NavData = NavSys ? NavSys->GetDefaultNavDataInstance() : nullptr;
		return NavData && !NavData->IsA<AAbstractNavData>();
	}

	bool FindApproachPoint(const UWorld* World, const FVector& From, const AActor* Target, float Clearance,
		FVector& OutPoint, float TurnDegrees)
	{
		if (!Target || !HasNavMesh(World))
		{
			return false;
		}
		// Only what blocks counts: a tree is as wide as its trunk, not its branches.
		FBox Bounds(ForceInit);
		Target->ForEachComponent<UPrimitiveComponent>(false, [&Bounds](const UPrimitiveComponent* Part)
		{
			if (Part->IsRegistered() && Part->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block && Part->IsCollisionEnabled())
			{
				Bounds += Part->Bounds.GetBox();
			}
		});
		if (!Bounds.IsValid)
		{
			return false;
		}
		const FVector Centre = Bounds.GetCenter();
		const FVector Side = (From - Centre).RotateAngleAxis(TurnDegrees, FVector::UpVector);
		FVector Edge = Bounds.GetClosestPointTo(FVector(Centre.X + Side.X, Centre.Y + Side.Y, Bounds.Min.Z));
		FVector Out = (Centre + Side - Edge).GetSafeNormal2D();
		if (Out.IsNearlyZero())
		{
			Out = Side.GetSafeNormal2D();
		}
		Edge += Out * Clearance;

		FNavLocation OnMesh;
		const UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		if (!NavSys->ProjectPointToNavigation(Edge, OnMesh, ProjectExtent))
		{
			return false;
		}
		OutPoint = OnMesh.Location;
		return true;
	}

	FVector PointAlongPath(UWorld* World, const FVector& From, const FVector& Goal, float Length)
	{
		const FVector Straight = From + (Goal - From).GetSafeNormal2D() * FMath::Min(Length, FVector::Dist2D(From, Goal));
		UNavigationSystemV1* NavSys = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
		if (!NavSys || !HasNavMesh(World))
		{
			return Straight;
		}
		const UNavigationPath* Path = NavSys->FindPathToLocationSynchronously(World, From, Goal);
		if (!Path || Path->PathPoints.Num() < 2)
		{
			return Straight;
		}
		float Left = Length;
		for (int32 i = 1; i < Path->PathPoints.Num(); ++i)
		{
			const FVector A = Path->PathPoints[i - 1];
			const FVector B = Path->PathPoints[i];
			const float Piece = FVector::Dist(A, B);
			if (Piece >= Left)
			{
				return FMath::Lerp(A, B, Left / FMath::Max(Piece, 1.f));
			}
			Left -= Piece;
		}
		return Path->PathPoints.Last();
	}
}
