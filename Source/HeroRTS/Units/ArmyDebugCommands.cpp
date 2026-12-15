// Console commands for trying the army before the barracks exists. Cheats: not in shipping builds.

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HeroRTS.h"
#include "Units/ArmySubsystem.h"
#include "Units/HeroUnit.h"
#include "Units/ArmyCommandComponent.h"

#if !UE_BUILD_SHIPPING

namespace HeroRTSArmyDebug
{
	/**
	 * HeroRTS.Army.Spawn [Count=3] [Team]
	 * With no team, spawns units for the first player (army cap applies) in front of their hero.
	 * With a team that isn't the player's, spawns uncapped enemy units further out.
	 */
	static void Spawn(const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client)
		{
			return;
		}
		UArmySubsystem* Army = World->GetSubsystem<UArmySubsystem>();
		APlayerController* PC = World->GetFirstPlayerController();
		AHeroRTSPlayerState* PS = PC ? PC->GetPlayerState<AHeroRTSPlayerState>() : nullptr;
		APawn* Hero = PC ? PC->GetPawn() : nullptr;
		if (!Army || !PS || !Hero)
		{
			UE_LOG(LogHeroRTS, Warning, TEXT("HeroRTS.Army.Spawn needs a player with a hero"));
			return;
		}

		const int32 Count = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), 1, 50) : 3;
		const bool bEnemy = Args.Num() > 1 && FCString::Atoi(*Args[1]) != PS->GetTeamId();
		const uint8 Team = bEnemy ? static_cast<uint8>(FCString::Atoi(*Args[1])) : PS->GetTeamId();

		const FVector Forward = Hero->GetActorForwardVector().GetSafeNormal2D();
		const FVector Centre = Hero->GetActorLocation() + Forward * (bEnemy ? 2000.f : 500.f);
		const TArray<FVector> Offsets = UArmyCommandComponent::ComputeFormationOffsets(Count, 160.f);
		const FRotator Facing = (bEnemy ? -Forward : Forward).Rotation();

		int32 Spawned = 0;
		for (const FVector& Offset : Offsets)
		{
			const FTransform Where(Facing, Centre + Offset);
			AHeroUnit* Unit = bEnemy
				? Army->SpawnUnitForTeam(Team, AHeroUnit::StaticClass(), Where)
				: Army->SpawnUnitFor(PS, AHeroUnit::StaticClass(), Where);
			Spawned += Unit ? 1 : 0;
		}
		UE_LOG(LogHeroRTS, Log, TEXT("Spawned %d of %d units for team %d (army %d/%d)"), Spawned, Count, Team,
			Army->GetArmySize(PS), Army->GetArmyCap(PS));
	}

	static FAutoConsoleCommandWithWorldAndArgs SpawnCommand(
		TEXT("HeroRTS.Army.Spawn"),
		TEXT("HeroRTS.Army.Spawn [Count] [Team]: spawn units for the player, or enemy units for another team."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Spawn),
		ECVF_Cheat);
}

#endif
