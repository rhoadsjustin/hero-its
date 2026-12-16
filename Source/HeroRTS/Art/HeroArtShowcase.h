#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HeroArtShowcase.generated.h"

class ACameraActor;
class AHeroCharacter;
class AHeroUnit;

/**
 * Art review stage, only with -HeroArtShowcase on the command line: lines up the heroes, units,
 * workers and buildings beside the player start, poses them, saves screenshots to
 * Saved/Screenshots/<platform>/HeroArt/ and quits. Run by scripts/cloud/art-showcase.sh.
 */
UCLASS()
class HERORTS_API UHeroArtShowcase : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

private:
	void Setup();
	void Shot(const FString& Name, const FVector& From, const FVector& LookAt, float Fov = 50.f);
	void At(float Seconds, TFunction<void()> Step);
	FVector Ground(const FVector& Point) const;

	FVector Base = FVector::ZeroVector;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AHeroCharacter>> Heroes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AHeroUnit>> Soldiers;
};
