#include "Buildings/BuildingsWorldSubsystem.h"

#include "Buildings/BuildingPlacementComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Player/HeroPlayerController.h"

void UBuildingsWorldSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	PostLoginHandle = FGameModeEvents::GameModePostLoginEvent.AddUObject(this, &ThisClass::HandlePostLogin);
}

void UBuildingsWorldSubsystem::Deinitialize()
{
	FGameModeEvents::GameModePostLoginEvent.Remove(PostLoginHandle);
	Super::Deinitialize();
}

bool UBuildingsWorldSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBuildingsWorldSubsystem::HandlePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	if (NewPlayer && NewPlayer->GetWorld() == GetWorld() && NewPlayer->IsA<AHeroPlayerController>())
	{
		EnsurePlacementComponent(NewPlayer);
	}
}

UBuildingPlacementComponent* UBuildingsWorldSubsystem::EnsurePlacementComponent(APlayerController* PC)
{
	if (!PC || !PC->HasAuthority())
	{
		return nullptr;
	}
	if (UBuildingPlacementComponent* Existing = PC->FindComponentByClass<UBuildingPlacementComponent>())
	{
		return Existing;
	}
	UBuildingPlacementComponent* Component = NewObject<UBuildingPlacementComponent>(PC, TEXT("BuildingPlacement"));
	PC->AddInstanceComponent(Component);
	Component->RegisterComponent();
	return Component;
}
