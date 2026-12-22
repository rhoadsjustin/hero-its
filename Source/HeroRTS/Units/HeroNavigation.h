#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/** Pathfinding helpers shared by units, workers and the enemy commander. Server only, like the navmesh. */
namespace HeroNavigation
{
	/** Whether the level has a real navmesh (straight-line-only nav data doesn't count). */
	HERORTS_API bool HasNavMesh(const UWorld* World);

	/**
	 * A reachable point beside Target, on the side facing From. A building or a tree is a hole in
	 * the navmesh, so its own location is no good as a path goal. Clearance is the gap (cm) from
	 * the target's edge. TurnDegrees moves the point round the target, to spread a crowd out.
	 * False without a navmesh or when nothing near the point is walkable.
	 */
	HERORTS_API bool FindApproachPoint(const UWorld* World, const FVector& From, const AActor* Target,
		float Clearance, FVector& OutPoint, float TurnDegrees = 0.f);

	/** The point Length cm along the path from From to Goal; along the straight line when there is no path. */
	HERORTS_API FVector PointAlongPath(UWorld* World, const FVector& From, const FVector& Goal, float Length);
}
