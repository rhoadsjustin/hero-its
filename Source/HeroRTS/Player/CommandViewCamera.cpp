#include "Player/CommandViewCamera.h"

#include "Camera/CameraComponent.h"
#include "Game/HeroMapInfo.h"
#include "GameFramework/SpringArmComponent.h"

ACommandViewCamera::ACommandViewCamera()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);

	Focus = CreateDefaultSubobject<USceneComponent>(TEXT("Focus"));
	RootComponent = Focus;

	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Focus);
	Arm->SetRelativeRotation(FRotator(Pitch, 0.f, 0.f));
	Arm->TargetArmLength = StartArmLength;
	Arm->bDoCollisionTest = false; // High above the map; terrain must not pull the camera in.
	Arm->bEnableCameraLag = true;
	Arm->CameraLagSpeed = 10.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Arm, USpringArmComponent::SocketName);
	Camera->FieldOfView = 55.f;
}

void ACommandViewCamera::Pan(const FVector2D& Direction, float Distance)
{
	if (Direction.IsNearlyZero())
	{
		return;
	}

	const FRotationMatrix YawMatrix(FRotator(0.f, GetActorRotation().Yaw, 0.f));
	const FVector Forward = YawMatrix.GetUnitAxis(EAxis::X);
	const FVector Right = YawMatrix.GetUnitAxis(EAxis::Y);
	const FVector Move = (Forward * Direction.Y + Right * Direction.X).GetClampedToMaxSize(1.f) * Distance;

	FVector Target = GetActorLocation() + Move;
	if (const AHeroMapInfo* Map = AHeroMapInfo::Get(GetWorld()))
	{
		Target = Map->ClampToPlayArea(Target);
	}
	SetActorLocation(Target);
}

void ACommandViewCamera::Zoom(float Delta)
{
	Arm->TargetArmLength = FMath::Clamp(Arm->TargetArmLength - Delta, MinArmLength, MaxArmLength);
}

void ACommandViewCamera::Rotate(float DeltaYaw)
{
	AddActorWorldRotation(FRotator(0.f, DeltaYaw, 0.f));
}

void ACommandViewCamera::FocusOn(const FVector& GroundLocation, float Yaw)
{
	SetActorLocationAndRotation(GroundLocation, FRotator(0.f, Yaw, 0.f));
	Arm->SetRelativeRotation(FRotator(Pitch, 0.f, 0.f));
	Arm->TargetArmLength = StartArmLength;
}

void ACommandViewCamera::MoveFocusTo(const FVector& GroundLocation)
{
	SetActorLocation(GroundLocation);
}

float ACommandViewCamera::GetZoomAlpha() const
{
	return FMath::GetRangePct(MinArmLength, MaxArmLength, Arm->TargetArmLength);
}
