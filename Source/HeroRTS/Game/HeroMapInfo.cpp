#include "Game/HeroMapInfo.h"

#include "Engine/World.h"
#include "EngineUtils.h"

const FName AHeroMapInfo::EnemyBaseTag(TEXT("EnemyBase"));
const FName AHeroMapInfo::TrainingDummyTag(TEXT("TrainingDummy"));
const FName AHeroMapInfo::GearSpotTag(TEXT("GearSpot"));

AHeroMapInfo* AHeroMapInfo::Get(const UWorld* World)
{
	if (World)
	{
		if (TActorIterator<AHeroMapInfo> It(World); It)
		{
			return *It;
		}
	}
	return nullptr;
}

TArray<AActor*> AHeroMapInfo::FindMarkers(const UWorld* World, FName Tag)
{
	TArray<AActor*> Found;
	if (World)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->ActorHasTag(Tag))
			{
				Found.Add(*It);
			}
		}
	}
	Found.Sort([](const AActor& A, const AActor& B) { return A.GetName() < B.GetName(); });
	return Found;
}

FVector AHeroMapInfo::ClampToPlayArea(const FVector& Point) const
{
	const FVector Centre = GetActorLocation();
	const FVector Offset = (Point - Centre).GetClampedToMaxSize2D(PlayRadius);
	return FVector(Centre.X + Offset.X, Centre.Y + Offset.Y, Point.Z);
}
