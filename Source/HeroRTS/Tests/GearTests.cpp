// Hero gear: what each piece does, how it survives death, and the guarded chests it comes from.

#include "Misc/AutomationTest.h"

#include "AbilitySystemComponent.h"
#include "Abilities/WarlordCombatLibrary.h"
#include "Abilities/WarlordCombatSettings.h"
#include "Components/BoxComponent.h"
#include "Economy/HeroWorker.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/DamageType.h"
#include "Gear/GearCache.h"
#include "Gear/GearGuard.h"
#include "Gear/HeroGear.h"
#include "Hero/HeroCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Units/HeroUnit.h"
#include "Units/HeroUnitAIController.h"
#include "Units/UnitTeams.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace HeroGearTests
{
	/** A throwaway game world with flat ground at Z = 0; destroyed when it goes out of scope. */
	struct FTestWorld
	{
		UWorld* World = nullptr;

		FTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);

			AActor* Ground = World->SpawnActor<AActor>();
			UBoxComponent* Box = NewObject<UBoxComponent>(Ground, TEXT("Ground"));
			Box->SetBoxExtent(FVector(20000.f, 20000.f, 50.f));
			Box->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Ground->SetRootComponent(Box);
			Box->RegisterComponent();
			Box->SetWorldLocation(FVector(0.f, 0.f, -50.f));
			World->Tick(LEVELTICK_All, 1.f / 60.f);
		}

		~FTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		AHeroRTSPlayerState* SpawnPlayer(uint8 Team) const
		{
			AHeroRTSPlayerState* PS = World->SpawnActor<AHeroRTSPlayerState>();
			PS->SetTeamId(Team);
			return PS;
		}

		template <typename T>
		T* Spawn(const FVector& Location) const
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<T>(T::StaticClass(), FTransform(Location), Params);
		}

		AHeroCharacter* SpawnHero(const FVector& Location, AHeroRTSPlayerState* PS) const
		{
			AHeroCharacter* Hero = Spawn<AHeroCharacter>(Location);
			Hero->InitCombat();
			Hero->SetPlayerState(PS);
			Hero->BindToPlayerState(PS);
			return Hero;
		}

		void SpawnSpot(const FVector& Location, std::initializer_list<FName> Tags) const
		{
			ATargetPoint* Point = Spawn<ATargetPoint>(Location);
			Point->Tags.Append(Tags);
		}

		TArray<AGearCache*> Chests() const
		{
			TArray<AGearCache*> Found;
			for (TActorIterator<AGearCache> It(World); It; ++It)
			{
				Found.Add(*It);
			}
			return Found;
		}
	};

	void KillGuards(AGearCache* Chest)
	{
		for (AGearGuard* Guard : Chest->GetGuards())
		{
			UGameplayStatics::ApplyDamage(Guard, 100000.f, nullptr, nullptr, UDamageType::StaticClass());
		}
	}
}

#define GEAR_TEST(Class, Name) \
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(Class, Name, EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

GEAR_TEST(FHeroGearInfoTest, "HeroRTS.Gear.Info")

bool FHeroGearInfoTest::RunTest(const FString& Parameters)
{
	int32 Battle = 0;
	for (int32 i = 0; i < HeroGear::Num; ++i)
	{
		const EHeroGear Gear = static_cast<EHeroGear>(i);
		TestFalse(TEXT("Has a name"), HeroGear::GetName(Gear).IsEmpty());
		TestFalse(TEXT("Has a description"), HeroGear::GetDescription(Gear).IsEmpty());
		TestNotNull(*FString::Printf(TEXT("%s has a model"), *HeroGear::GetName(Gear).ToString()), HeroGear::LoadMesh(Gear));
		Battle += HeroGear::IsBattleGear(Gear) ? 1 : 0;
	}
	TestEqual(TEXT("Half is battle gear"), Battle * 2, HeroGear::Num);

	FRandomStream Random(3);
	const TArray<EHeroGear> Deck = HeroGear::MakeShuffledDeck(Random);
	TestEqual(TEXT("The deck has every piece"), Deck.Num(), HeroGear::Num);
	TestEqual(TEXT("and no repeats"), TSet<EHeroGear>(Deck).Num(), HeroGear::Num);
	return true;
}

GEAR_TEST(FHeroGearBattleTest, "HeroRTS.Gear.BattleEffects")

bool FHeroGearBattleTest::RunTest(const FString& Parameters)
{
	HeroGearTests::FTestWorld W;
	const UHeroGearSettings& Settings = UHeroGearSettings::Get();
	AHeroRTSPlayerState* PS = W.SpawnPlayer(0);
	AHeroCharacter* Hero = W.SpawnHero(FVector(0.f, 0.f, 100.f), PS);
	const float BaseHealth = UWarlordCombatSettings::Get().MaxHealth;

	int32 Notices = 0;
	PS->OnGearChanged.AddLambda([&Notices](AHeroRTSPlayerState*, EHeroGear) { ++Notices; });

	TestEqual(TEXT("No bonus without gear"), UWarlordCombatLibrary::GetOutgoingDamageMultiplier(Hero), 1.f);
	TestTrue(TEXT("Whetstone granted"), PS->GrantGear(EHeroGear::RuneWhetstone));
	TestFalse(TEXT("Not granted twice"), PS->GrantGear(EHeroGear::RuneWhetstone));
	TestEqual(TEXT("Whetstone raises hero damage"), UWarlordCombatLibrary::GetOutgoingDamageMultiplier(Hero), Settings.WhetstoneDamageMultiplier);

	// A wounded hero gains the cloak's health on top of what it has.
	Hero->TakeDamage(400.f, FDamageEvent(), nullptr, nullptr);
	PS->GrantGear(EHeroGear::BearhideCloak);
	TestEqual(TEXT("Cloak raises maximum health"), Hero->GetMaxHealth(), BaseHealth + Settings.CloakBonusHealth);
	TestEqual(TEXT("and current health by the same"), Hero->GetHealth(), BaseHealth - 400.f + Settings.CloakBonusHealth);

	// A new hero for the same player (a respawn) keeps the gear and starts at full health.
	AHeroCharacter* Respawned = W.SpawnHero(FVector(500.f, 0.f, 100.f), PS);
	TestEqual(TEXT("Respawned hero keeps the cloak"), Respawned->GetMaxHealth(), BaseHealth + Settings.CloakBonusHealth);
	TestEqual(TEXT("Respawned hero is at full health"), Respawned->GetHealth(), Respawned->GetMaxHealth());

	TestEqual(TEXT("Bash cooldown without the gauntlet"), HeroGear::GetBashCooldownScale(PS), 1.f);
	PS->GrantGear(EHeroGear::StormGauntlet);
	TestEqual(TEXT("Gauntlet shortens the bash cooldown"), HeroGear::GetBashCooldownScale(PS), Settings.GauntletBashCooldownScale);
	TestEqual(TEXT("One notice per piece"), Notices, 3);
	TestEqual(TEXT("Newest piece"), PS->GetLastGear(), EHeroGear::StormGauntlet);
	return true;
}

GEAR_TEST(FHeroGearCommandTest, "HeroRTS.Gear.CommandEffects")

bool FHeroGearCommandTest::RunTest(const FString& Parameters)
{
	HeroGearTests::FTestWorld W;
	const UHeroGearSettings& Settings = UHeroGearSettings::Get();
	AHeroRTSPlayerState* PS = W.SpawnPlayer(0);
	AHeroRTSPlayerState* Rival = W.SpawnPlayer(1);
	AHeroUnit* Mine = W.Spawn<AHeroUnit>(FVector(0.f, 0.f, 100.f));
	Mine->SetOwningPlayer(PS);
	AHeroUnit* Theirs = W.Spawn<AHeroUnit>(FVector(3000.f, 0.f, 100.f));
	Theirs->SetOwningPlayer(Rival);

	PS->GrantGear(EHeroGear::JarlsBanner);
	TestEqual(TEXT("Banner raises my soldiers' damage"), Mine->GetOutgoingDamage(), Mine->GetAttackDamage() * Settings.BannerUnitDamageMultiplier);
	TestEqual(TEXT("but not a rival's"), Theirs->GetOutgoingDamage(), Theirs->GetAttackDamage());

	TestEqual(TEXT("Gather speed without the ring"), HeroGear::GetGatherSpeed(PS), 1.f);
	PS->GrantGear(EHeroGear::StewardsRing);
	TestEqual(TEXT("Ring speeds up gathering"), HeroGear::GetGatherSpeed(PS), Settings.RingGatherSpeed);
	PS->GrantGear(EHeroGear::MusterHorn);
	TestEqual(TEXT("Horn speeds up training"), HeroGear::GetTrainSpeed(PS), Settings.HornTrainSpeed);
	TestEqual(TEXT("Nobody's gear changes nothing"), HeroGear::GetTrainSpeed(nullptr), 1.f);
	return true;
}

GEAR_TEST(FHeroGearChestTest, "HeroRTS.Gear.ChestAndPickup")

bool FHeroGearChestTest::RunTest(const FString& Parameters)
{
	HeroGearTests::FTestWorld W;
	AGearCache* Chest = W.Spawn<AGearCache>(FVector::ZeroVector);
	Chest->Setup(EHeroGear::MusterHorn, /*bHard*/ true);
	const int32 Guards = UHeroGearSettings::Get().HardGuardCount + 1;
	TestEqual(TEXT("A hard spot has its guards and a champion"), Chest->GetLivingGuards(), Guards);
	int32 Champions = 0;
	for (const AGearGuard* Guard : Chest->GetGuards())
	{
		if (Guard->IsA<AGearGuardChampion>())
		{
			++Champions;
			TestEqual(TEXT("The champion is bigger, once"), static_cast<float>(Guard->GetActorScale3D().X), AGearGuardChampion::BodyScale, 0.01f);
			TestTrue(TEXT("and tougher"), Guard->GetMaxHealth() > GetDefault<AGearGuard>()->GetMaxHealth());
		}
	}
	TestEqual(TEXT("One champion"), Champions, 1);

	AHeroRTSPlayerState* PS = W.SpawnPlayer(0);
	AHeroCharacter* Hero = W.SpawnHero(FVector(50.f, 0.f, 100.f), PS);
	Chest->CheckPickup();
	TestFalse(TEXT("Shut while guarded"), Chest->IsOpen());
	TestEqual(TEXT("Contents stay secret while guarded"), Chest->GetGear(), EHeroGear::Count);

	HeroGearTests::KillGuards(Chest);
	TestEqual(TEXT("Guards are dead"), Chest->GetLivingGuards(), 0);
	Chest->CheckPickup();
	TestTrue(TEXT("Open once the guards are dead"), Chest->IsOpen());
	TestFalse(TEXT("Not taken in the same moment"), PS->HasGear(EHeroGear::MusterHorn));

	Hero->SetActorLocation(FVector(2000.f, 0.f, 100.f));
	Chest->CheckPickup();
	TestFalse(TEXT("Out of reach"), PS->HasGear(EHeroGear::MusterHorn));
	Hero->SetActorLocation(FVector(50.f, 0.f, 100.f));
	Chest->CheckPickup();
	TestTrue(TEXT("Walking up to it takes it"), PS->HasGear(EHeroGear::MusterHorn));
	TestTrue(TEXT("The chest is gone"), !IsValid(Chest) || Chest->IsActorBeingDestroyed());
	return true;
}

GEAR_TEST(FHeroGearGuardTest, "HeroRTS.Gear.GuardRules")

bool FHeroGearGuardTest::RunTest(const FString& Parameters)
{
	HeroGearTests::FTestWorld W;
	AGearGuard* Guard = W.Spawn<AGearGuard>(FVector(0.f, 0.f, 100.f));
	Guard->SetTeamId(HeroRTSTeams::Neutral);
	Guard->SetPost(Guard->GetActorLocation(), FRotator::ZeroRotator);

	AHeroRTSPlayerState* PS = W.SpawnPlayer(0);
	AHeroWorker* Worker = W.Spawn<AHeroWorker>(FVector(150.f, 0.f, 100.f));
	Worker->SetOwningPlayer(PS);
	AHeroUnit* WaveUnit = W.Spawn<AHeroUnit>(FVector(200.f, 0.f, 100.f));
	WaveUnit->SetTeamId(1);
	TestNull(TEXT("Workers and the AI's waves pass in peace"), AHeroUnitAIController::FindNearestEnemy(Guard, 1000.f));
	TestTrue(TEXT("A wave unit doesn't pick the guard"), AHeroUnitAIController::FindNearestEnemy(WaveUnit, 1000.f) != Guard);

	AHeroUnit* Soldier = W.Spawn<AHeroUnit>(FVector(400.f, 0.f, 100.f));
	Soldier->SetOwningPlayer(PS);
	TestTrue(TEXT("A player's soldier is a target"), AHeroUnitAIController::FindNearestEnemy(Guard, 1000.f) == Soldier);
	AHeroCharacter* Hero = W.SpawnHero(FVector(300.f, 0.f, 100.f), PS);
	TestTrue(TEXT("So is a hero"), AHeroUnitAIController::FindNearestEnemy(Guard, 1000.f) == Hero);

	// Drawn too far away: it walks home, and heals once there.
	UGameplayStatics::ApplyDamage(Guard, 50.f, nullptr, nullptr, UDamageType::StaticClass());
	TestTrue(TEXT("Guard is hurt"), Guard->GetHealth() < Guard->GetMaxHealth());
	Guard->SetActorLocation(FVector(1500.f, 0.f, 100.f));
	Guard->OrderAttack(Hero);
	Guard->CheckPost();
	TestTrue(TEXT("Gives up and goes home"), Guard->IsReturning() && Guard->GetOrder().Type == EHeroUnitOrderType::Move);
	TestTrue(TEXT("Still hurt on the way"), Guard->GetHealth() < Guard->GetMaxHealth());
	Guard->SetActorLocation(FVector(0.f, 0.f, 100.f));
	Guard->OrderStop();
	Guard->CheckPost();
	TestFalse(TEXT("Back at its post"), Guard->IsReturning());
	TestEqual(TEXT("Healed at its post"), Guard->GetHealth(), Guard->GetMaxHealth());
	return true;
}

GEAR_TEST(FHeroGearSpotsTest, "HeroRTS.Gear.Spots")

bool FHeroGearSpotsTest::RunTest(const FString& Parameters)
{
	FRandomStream Random(11);
	{
		// The shape of the V1 map: three home spots, one hard, three others. One of those stays empty.
		HeroGearTests::FTestWorld W;
		const TArray<FVector> Always = { FVector(-3600, 0, 0), FVector(1800, 3118, 0), FVector(1800, -3118, 0), FVector(0, 0, 0) };
		for (int32 i = 0; i < 3; ++i)
		{
			W.SpawnSpot(Always[i], { HeroGear::SpotTag, HeroGear::HomeSpotTag });
		}
		W.SpawnSpot(Always[3], { HeroGear::SpotTag, HeroGear::HardSpotTag });
		W.SpawnSpot(FVector(8200, 0, 0), { HeroGear::SpotTag });
		W.SpawnSpot(FVector(-4100, 7101, 0), { HeroGear::SpotTag });
		W.SpawnSpot(FVector(-4100, -7101, 0), { HeroGear::SpotTag });
		TestEqual(TEXT("One chest per piece of gear"), AGearCache::SpawnAll(W.World, FVector::ZeroVector, FVector::ForwardVector, Random), HeroGear::Num);
		const TArray<AGearCache*> Chests = W.Chests();
		for (const FVector& Spot : Always)
		{
			const AGearCache* const* Found = Chests.FindByPredicate([&Spot](const AGearCache* C) { return FVector::Dist2D(C->GetActorLocation(), Spot) < 10.f; });
			TestNotNull(TEXT("Home and hard spots are never empty"), Found);
			if (Found && Spot.IsNearlyZero())
			{
				TestEqual(TEXT("The hard spot has the champion"), (*Found)->GetLivingGuards(), UHeroGearSettings::Get().HardGuardCount + 1);
			}
		}
	}
	{
		HeroGearTests::FTestWorld W;
		TestEqual(TEXT("A map without spots uses the fallback ones"),
			AGearCache::SpawnAll(W.World, FVector(0, 0, 100), FVector::ForwardVector, Random), UHeroGearSettings::Get().FallbackSpots.Num());
	}
	return true;
}

#endif
