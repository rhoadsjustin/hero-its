#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HeroMapShowcase.generated.h"

class ACameraActor;

/**
 * Review screenshots of the map, only with -HeroMapShowcase (scripts/cloud/map-showcase.sh). Puts a
 * small settlement on the first hold for scale, then visits fixed cameras: the whole map, the hold,
 * the guarded spots, a war road, and the command camera at its default and furthest zoom.
 */
UCLASS()
class HERORTS_API UHeroMapShowcase : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

private:
	void Setup();
	void TakeNext();
	/** The ground under a point given in metres from the map's centre. */
	FVector Ground(float X, float Y) const;

	struct FShot
	{
		FString Name;
		FVector From;
		FVector LookAt;
		float Fov = 60.f;
		bool bFog = true;
	};
	TArray<FShot> Shots;
	int32 NextShot = 0;

	UPROPERTY()
	TObjectPtr<ACameraActor> Camera;
};
