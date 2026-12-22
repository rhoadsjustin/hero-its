#include "Feedback/HeroBurst.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AHeroBurst::AHeroBurst()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	for (int32 Index = 0; Index < MaxChunks; ++Index)
	{
		UStaticMeshComponent* Chunk = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Chunk%d"), Index));
		Chunk->SetupAttachment(RootComponent);
		Chunk->SetUsingAbsoluteLocation(true);
		Chunk->SetUsingAbsoluteRotation(true);
		Chunk->SetUsingAbsoluteScale(true);
		Chunk->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Chunk->SetCanEverAffectNavigation(false);
		Chunk->SetCastShadow(false);
		Chunk->SetVisibility(false);
		if (Cube.Succeeded())
		{
			Chunk->SetStaticMesh(Cube.Object);
		}
		if (ShapeMaterial.Succeeded())
		{
			Chunk->SetMaterial(0, ShapeMaterial.Object);
		}
		Chunks.Add(Chunk);
	}
}

void AHeroBurst::Start(const FLinearColor& Color, int32 Count, float Seconds)
{
	Active = FMath::Clamp(Count, 1, MaxChunks);
	Age = 0.f;
	Duration = FMath::Max(0.05f, Seconds);
	if (!Material && Chunks[0]->GetMaterial(0))
	{
		Material = UMaterialInstanceDynamic::Create(Chunks[0]->GetMaterial(0), this);
		for (UStaticMeshComponent* Chunk : Chunks)
		{
			Chunk->SetMaterial(0, Material);
		}
	}
	if (Material)
	{
		Material->SetVectorParameterValue(TEXT("Color"), Color);
	}
	for (int32 Index = 0; Index < Chunks.Num(); ++Index)
	{
		Chunks[Index]->SetVisibility(Index < Active);
	}
	SetActorTickEnabled(true);
	Tick(0.f); // in place before the first frame draws
}

void AHeroBurst::PlaySpray(const FVector& Origin, const FLinearColor& Color, int32 Count, float Size, float Speed, float Seconds)
{
	Shape = EHeroBurstShape::Spray;
	Scale = FVector(Size / 100.f);
	FloorZ = Origin.Z - 400.f;
	Positions.Reset();
	Velocities.Reset();
	for (int32 Index = 0; Index < MaxChunks; ++Index)
	{
		FVector Direction = FMath::VRand();
		Direction.Z = FMath::Abs(Direction.Z) + 0.35f;
		Positions.Add(Origin + Direction * Size * 0.5f);
		Velocities.Add(Direction.GetSafeNormal() * Speed * FMath::FRandRange(0.5f, 1.f));
	}
	Start(Color, Count, Seconds);
}

void AHeroBurst::PlayRing(const FVector& Origin, const FLinearColor& Color, int32 Count, float Size, float Radius, float Seconds)
{
	Shape = EHeroBurstShape::Ring;
	Scale = FVector(Size / 100.f);
	Positions.Reset();
	Velocities.Reset();
	const int32 Used = FMath::Clamp(Count, 1, MaxChunks);
	for (int32 Index = 0; Index < MaxChunks; ++Index)
	{
		const FVector Direction = FRotator(0.f, 360.f * Index / Used, 0.f).Vector();
		Positions.Add(Origin);
		Velocities.Add(Direction * Radius);
	}
	Start(Color, Used, Seconds);
}

void AHeroBurst::PlayBolt(const FVector& From, const FVector& To, const FLinearColor& Color, float Seconds)
{
	Shape = EHeroBurstShape::Bolt;
	Scale = FVector(0.9f, 0.06f, 0.06f);
	Positions = { From };
	Velocities = { To - From };
	Start(Color, 1, Seconds);
}

void AHeroBurst::Stop()
{
	Age = Duration;
	for (UStaticMeshComponent* Chunk : Chunks)
	{
		Chunk->SetVisibility(false);
	}
	SetActorTickEnabled(false);
}

void AHeroBurst::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Age >= Duration)
	{
		Stop();
		return;
	}
	const float Alpha = Age / Duration;
	for (int32 Index = 0; Index < Active; ++Index)
	{
		FVector At = Positions[Index];
		FRotator Turn = FRotator::ZeroRotator;
		FVector Size = Scale;
		switch (Shape)
		{
		case EHeroBurstShape::Spray:
			At += Velocities[Index] * Age + FVector(0.f, 0.f, -490.f) * Age * Age;
			At.Z = FMath::Max(At.Z, FloorZ);
			Turn = FRotator(Age * 500.f + Index * 40.f, Index * 77.f, Age * 300.f);
			Size *= 1.f - Alpha;
			break;
		case EHeroBurstShape::Ring:
			// Fast at first, then easing out to the full radius.
			At += Velocities[Index] * (1.f - FMath::Square(1.f - Alpha));
			Turn = Velocities[Index].Rotation();
			Size *= 1.f - Alpha * Alpha;
			break;
		case EHeroBurstShape::Bolt:
			At += Velocities[Index] * Alpha;
			Turn = Velocities[Index].Rotation();
			break;
		}
		Chunks[Index]->SetWorldLocationAndRotation(At, Turn);
		Chunks[Index]->SetWorldScale3D(Size);
	}
}
