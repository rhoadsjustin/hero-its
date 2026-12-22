#include "Misc/AutomationTest.h"
#include "Economy/ResourceNode.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/HeroMapInfo.h"
#include "GameFramework/PlayerStart.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const TCHAR* V1Map = TEXT("/Game/Maps/ThreeHolds.ThreeHolds");

	struct FHold
	{
		FString Name;
		FVector At;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroMapFairnessTest, "HeroRTS.Map.HoldsAreFair",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroMapFairnessTest::RunTest(const FString& Parameters)
{
	const UWorld* World = LoadObject<UWorld>(nullptr, V1Map);
	if (!TestNotNull(TEXT("The V1 map loads"), World))
	{
		return false;
	}

	TArray<FHold> Holds;
	TArray<const AResourceNode*> Nodes;
	TArray<FVector> Spots;
	int32 HardSpots = 0, HomeSpots = 0;
	const AHeroMapInfo* Info = nullptr;
	for (const AActor* Actor : World->PersistentLevel->Actors)
	{
		if (const APlayerStart* Start = Cast<APlayerStart>(Actor))
		{
			Holds.Add({ Start->PlayerStartTag.ToString(), Start->GetActorLocation() });
		}
		else if (const AResourceNode* Node = Cast<AResourceNode>(Actor))
		{
			Nodes.Add(Node);
		}
		else if (const AHeroMapInfo* Found = Cast<AHeroMapInfo>(Actor))
		{
			Info = Found;
		}
		else if (Actor && Actor->ActorHasTag(AHeroMapInfo::EnemyBaseTag))
		{
			Holds.Add({ TEXT("Enemy"), Actor->GetActorLocation() });
		}
		else if (Actor && Actor->ActorHasTag(AHeroMapInfo::GearSpotTag))
		{
			Spots.Add(Actor->GetActorLocation());
			HardSpots += Actor->ActorHasTag(TEXT("GearSpotHard")) ? 1 : 0;
			HomeSpots += Actor->ActorHasTag(TEXT("GearSpotHome")) ? 1 : 0;
		}
	}

	TestNotNull(TEXT("Map info"), Info);
	TestTrue(TEXT("A start tagged Player1"), Holds.ContainsByPredicate([](const FHold& H) { return H.Name == TEXT("Player1"); }));
	TestTrue(TEXT("A start tagged Player2"), Holds.ContainsByPredicate([](const FHold& H) { return H.Name == TEXT("Player2"); }));
	TestEqual(TEXT("Guarded spots"), Spots.Num(), 7);
	TestEqual(TEXT("Hard spots"), HardSpots, 1);
	TestEqual(TEXT("Spots in front of the holds"), HomeSpots, 3);
	if (!TestEqual(TEXT("Three holds"), Holds.Num(), 3))
	{
		return false;
	}

	// Every hold is as far from the next one, and well past the old map's 22.5 m.
	const float Gap = FVector::Dist2D(Holds[0].At, Holds[1].At);
	TestTrue(FString::Printf(TEXT("Holds are at least 100 m apart (%.0f cm)"), Gap), Gap >= 10000.f);
	TestEqual(TEXT("0-2 is as far as 0-1"), (float)FVector::Dist2D(Holds[0].At, Holds[2].At), Gap, 5.f);
	TestEqual(TEXT("1-2 is as far as 0-1"), (float)FVector::Dist2D(Holds[1].At, Holds[2].At), Gap, 5.f);

	// The same wood, stone and guarded spots at the same distances from each.
	auto Profile = [&](const FHold& Hold)
	{
		TArray<int32> Distances;
		for (const AResourceNode* Node : Nodes)
		{
			const int32 Metres = FMath::RoundToInt(FVector::Dist2D(Hold.At, Node->GetActorLocation()) / 100.f);
			Distances.Add(Metres * 2 + (Node->GetResourceType() == EHeroResource::Wood ? 0 : 1));
		}
		for (const FVector& Spot : Spots)
		{
			Distances.Add(-FMath::RoundToInt(FVector::Dist2D(Hold.At, Spot) / 100.f));
		}
		Distances.Sort();
		return Distances;
	};
	const TArray<int32> First = Profile(Holds[0]);
	TestTrue(FString::Printf(TEXT("%s and %s have the same surroundings"), *Holds[0].Name, *Holds[1].Name), First == Profile(Holds[1]));
	TestTrue(FString::Printf(TEXT("%s and %s have the same surroundings"), *Holds[0].Name, *Holds[2].Name), First == Profile(Holds[2]));

	for (const FHold& Hold : Holds)
	{
		int32 Wood = 0, Stone = 0;
		for (const AResourceNode* Node : Nodes)
		{
			if (FVector::Dist2D(Hold.At, Node->GetActorLocation()) < 4000.f)
			{
				(Node->GetResourceType() == EHeroResource::Wood ? Wood : Stone)++;
			}
		}
		TestTrue(FString::Printf(TEXT("%s has wood (%d) and stone (%d) close by"), *Hold.Name, Wood, Stone), Wood >= 10 && Stone >= 4);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroMapBoundsTest, "HeroRTS.Map.CameraStaysInPlayArea",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroMapBoundsTest::RunTest(const FString& Parameters)
{
	AHeroMapInfo* Info = NewObject<AHeroMapInfo>();
	Info->PlayRadius = 1000.f;
	const FVector Inside(300.f, -400.f, 55.f);
	TestEqual(TEXT("Points inside are left alone"), Info->ClampToPlayArea(Inside), Inside);
	const FVector Out = Info->ClampToPlayArea(FVector(3000.f, 4000.f, 55.f));
	TestTrue(TEXT("Points outside come back to the edge, at the same height"), Out.Equals(FVector(600.f, 800.f, 55.f), 0.1f));
	return true;
}

#endif
