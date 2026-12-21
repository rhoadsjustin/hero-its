#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HeroBurst.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/** What a burst of chunks looks like. */
UENUM()
enum class EHeroBurstShape : uint8
{
	/** Chunks thrown out from a point; they fall and shrink. */
	Spray,
	/** Chunks racing outward along the ground in a circle. */
	Ring,
	/** A single long sliver flying from one point to another (a tower's arrow). */
	Bolt
};

/**
 * A short-lived puff of flat-coloured low-poly chunks: hits, deaths, falling buildings, War Cry,
 * order markers and tower shots. Matches the game's art style and needs no effect assets.
 * Local and cosmetic only. UHeroFeedbackSubsystem keeps a small pool of these.
 */
UCLASS(NotPlaceable, Transient)
class HERORTS_API AHeroBurst : public AActor
{
	GENERATED_BODY()

public:
	AHeroBurst();

	virtual void Tick(float DeltaSeconds) override;

	/** Chunks thrown from Origin. Size is a chunk's width and Speed its launch speed, in cm. */
	void PlaySpray(const FVector& Origin, const FLinearColor& Color, int32 Count, float Size, float Speed, float Seconds);

	/** A ring that reaches Radius after Seconds. */
	void PlayRing(const FVector& Origin, const FLinearColor& Color, int32 Count, float Size, float Radius, float Seconds);

	void PlayBolt(const FVector& From, const FVector& To, const FLinearColor& Color, float Seconds);

	bool IsPlaying() const { return Age < Duration; }

	static constexpr int32 MaxChunks = 20;

private:
	void Start(const FLinearColor& Color, int32 Count, float Seconds);
	void Stop();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Chunks;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	EHeroBurstShape Shape = EHeroBurstShape::Spray;
	TArray<FVector> Positions;
	TArray<FVector> Velocities;
	FVector Scale = FVector::OneVector;
	float FloorZ = 0.f;
	int32 Active = 0;
	float Age = 0.f;
	float Duration = 0.f;
};
