#include "Misc/AutomationTest.h"

#include "AbilitySystemComponent.h"
#include "Abilities/WarCryBuffComponent.h"
#include "Abilities/WarlordAbilities.h"
#include "Abilities/WarlordCombatLibrary.h"
#include "Abilities/WarlordCombatSettings.h"
#include "Abilities/WarlordGameplayTags.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "Hero/HeroCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Units/HeroUnit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace WarlordTest
{
	/** A bare game world for one test; destroyed when this goes out of scope. */
	struct FScopedWorld
	{
		UWorld* World = nullptr;

		FScopedWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
		}

		~FScopedWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		AHeroRTSPlayerState* SpawnPlayer(uint8 Team, EFactionAge Age = EFactionAge::Age1) const
		{
			AHeroRTSPlayerState* PS = World->SpawnActor<AHeroRTSPlayerState>();
			PS->SetTeamId(Team);
			PS->SetFactionAge(Age);
			return PS;
		}

		/** A hero at Location facing +X, owned by PS (may be null), with combat set up. */
		AHeroCharacter* SpawnHero(const FVector& Location, AHeroRTSPlayerState* PS, float Yaw = 0.f) const
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AHeroCharacter* Hero = World->SpawnActor<AHeroCharacter>(Location, FRotator(0.f, Yaw, 0.f), Params);
			if (Hero)
			{
				Hero->InitCombat();
				if (PS)
				{
					Hero->SetPlayerState(PS);
					Hero->BindToPlayerState(PS);
				}
			}
			return Hero;
		}
	};

	bool HasAbility(AHeroCharacter* Hero, TSubclassOf<UGameplayAbility> Class)
	{
		return Hero->GetAbilitySystemComponent()->FindAbilitySpecFromClass(Class) != nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSWarlordComboTest, "HeroRTS.Warlord.Combo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSWarlordComboTest::RunTest(const FString& Parameters)
{
	FWarlordWeaponStats Sword;
	Sword.ComboDamage = {10.f, 20.f, 30.f};
	Sword.ComboWindow = 1.f;

	TestEqual(TEXT("First swing starts the combo"), AHeroCharacter::ComputeNextComboIndex(5.0, -1000.0, -1, Sword), 0);
	TestEqual(TEXT("Quick follow-up chains"), AHeroCharacter::ComputeNextComboIndex(5.5, 5.0, 0, Sword), 1);
	TestEqual(TEXT("Third hit"), AHeroCharacter::ComputeNextComboIndex(6.0, 5.5, 1, Sword), 2);
	TestEqual(TEXT("Combo wraps after the last hit"), AHeroCharacter::ComputeNextComboIndex(6.5, 6.0, 2, Sword), 0);
	TestEqual(TEXT("Too slow resets"), AHeroCharacter::ComputeNextComboIndex(8.0, 6.0, 1, Sword), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSWarlordTargetingTest, "HeroRTS.Warlord.Targeting",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSWarlordTargetingTest::RunTest(const FString& Parameters)
{
	WarlordTest::FScopedWorld W;
	AHeroRTSPlayerState* Mine = W.SpawnPlayer(0);
	AHeroRTSPlayerState* Theirs = W.SpawnPlayer(1);

	AHeroCharacter* Hero = W.SpawnHero(FVector(0, 0, 100), Mine);
	AHeroCharacter* NearEnemy = W.SpawnHero(FVector(150, 0, 100), Theirs);
	AHeroCharacter* SideEnemy = W.SpawnHero(FVector(120, 120, 100), Theirs);
	AHeroCharacter* BehindEnemy = W.SpawnHero(FVector(-150, 0, 100), Theirs);
	AHeroCharacter* FarEnemy = W.SpawnHero(FVector(900, 0, 100), Theirs);
	AHeroCharacter* Friend = W.SpawnHero(FVector(100, -20, 100), Mine);
	AHeroCharacter* NoTeam = W.SpawnHero(FVector(160, -60, 100), nullptr);

	TestTrue(TEXT("Same team is friendly"), UWarlordCombatLibrary::AreFriendly(Hero, Friend));
	TestFalse(TEXT("Other team is not friendly"), UWarlordCombatLibrary::AreFriendly(Hero, NearEnemy));
	TestFalse(TEXT("No team is never friendly"), UWarlordCombatLibrary::AreFriendly(Hero, NoTeam));

	const TArray<AActor*> All = {NearEnemy, SideEnemy, BehindEnemy, FarEnemy, Friend, NoTeam, Hero};
	const FWarlordWeaponStats& Sword = UWarlordCombatSettings::Get().Age1Weapon;
	const FWarlordWeaponStats& Axe = UWarlordCombatSettings::Get().Age2Weapon;

	const TArray<AActor*> SwordHits = UWarlordCombatLibrary::FilterTargetsInArc(Hero, All, Hero->GetActorLocation(),
		Hero->GetActorForwardVector(), Sword.Range, Sword.ArcDegrees, Sword.MaxTargets);
	TestEqual(TEXT("Sword hits one target"), SwordHits.Num(), 1);
	TestTrue(TEXT("Sword hits the nearest enemy in front"), SwordHits.Contains(NearEnemy));

	const TArray<AActor*> AxeHits = UWarlordCombatLibrary::FilterTargetsInArc(Hero, All, Hero->GetActorLocation(),
		Hero->GetActorForwardVector(), Axe.Range, Axe.ArcDegrees, Axe.MaxTargets);
	TestTrue(TEXT("Axe cleaves more than one"), AxeHits.Num() > 1);
	TestTrue(TEXT("Axe hits the side enemy"), AxeHits.Contains(SideEnemy));
	TestTrue(TEXT("Axe hits the teamless dummy"), AxeHits.Contains(NoTeam));
	TestFalse(TEXT("Never hits behind"), AxeHits.Contains(BehindEnemy));
	TestFalse(TEXT("Never hits out of range"), AxeHits.Contains(FarEnemy));
	TestFalse(TEXT("Never hits a friend"), AxeHits.Contains(Friend));
	TestFalse(TEXT("Never hits itself"), AxeHits.Contains(Hero));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSWarlordAgeSwapTest, "HeroRTS.Warlord.AgeSwap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSWarlordAgeSwapTest::RunTest(const FString& Parameters)
{
	WarlordTest::FScopedWorld W;
	AHeroRTSPlayerState* PS = W.SpawnPlayer(0);
	AHeroCharacter* Hero = W.SpawnHero(FVector(0, 0, 100), PS);
	if (!TestNotNull(TEXT("Hero spawned"), Hero))
	{
		return false;
	}

	TestTrue(TEXT("Attack granted"), WarlordTest::HasAbility(Hero, UWarlordAbility_Attack::StaticClass()));
	TestTrue(TEXT("Block granted"), WarlordTest::HasAbility(Hero, UWarlordAbility_Block::StaticClass()));
	TestTrue(TEXT("Shield Bash granted"), WarlordTest::HasAbility(Hero, UWarlordAbility_ShieldBash::StaticClass()));
	TestFalse(TEXT("No War Cry in Age 1"), WarlordTest::HasAbility(Hero, UWarlordAbility_WarCry::StaticClass()));
	TestTrue(TEXT("Starts with the sword"), Hero->GetWeaponAge() == EFactionAge::Age1);
	TestEqual(TEXT("Full health"), Hero->GetHealth(), UWarlordCombatSettings::Get().MaxHealth);

	PS->SetFactionAge(EFactionAge::Age2);
	TestTrue(TEXT("Age 2 swaps to the axe"), Hero->GetWeaponAge() == EFactionAge::Age2);
	TestEqual(TEXT("Axe stats in use"), Hero->GetCurrentWeaponStats().MaxTargets, UWarlordCombatSettings::Get().Age2Weapon.MaxTargets);
	TestTrue(TEXT("War Cry unlocked in Age 2"), WarlordTest::HasAbility(Hero, UWarlordAbility_WarCry::StaticClass()));

	PS->SetFactionAge(EFactionAge::Age1);
	TestFalse(TEXT("War Cry removed if the age goes back"), WarlordTest::HasAbility(Hero, UWarlordAbility_WarCry::StaticClass()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSWarlordBlockTest, "HeroRTS.Warlord.DamageAndBlock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSWarlordBlockTest::RunTest(const FString& Parameters)
{
	WarlordTest::FScopedWorld W;
	AHeroCharacter* Attacker = W.SpawnHero(FVector(0, 0, 100), W.SpawnPlayer(1));
	// Defender faces the attacker (yaw 180 = facing -X).
	AHeroCharacter* Defender = W.SpawnHero(FVector(150, 0, 100), W.SpawnPlayer(0), 180.f);
	if (!TestNotNull(TEXT("Heroes spawned"), Defender) || !Attacker)
	{
		return false;
	}

	const float Start = Defender->GetHealth();
	UGameplayStatics::ApplyDamage(Defender, 100.f, nullptr, Attacker, UDamageType::StaticClass());
	TestEqual(TEXT("Unblocked hit takes full damage"), Defender->GetHealth(), Start - 100.f);

	Defender->PressAbilityInput(EWarlordAbilityInput::Block);
	UAbilitySystemComponent* ASC = Defender->GetAbilitySystemComponent();
	TestTrue(TEXT("Blocking tag while held"), ASC->HasMatchingGameplayTag(WarlordTags::State_Blocking));

	UGameplayStatics::ApplyDamage(Defender, 100.f, nullptr, Attacker, UDamageType::StaticClass());
	const float Expected = Start - 100.f - 100.f * UWarlordCombatSettings::Get().BlockDamageTaken;
	TestEqual(TEXT("Frontal hit is reduced by the block"), Defender->GetHealth(), Expected, 0.01f);

	Defender->ReleaseAbilityInput(EWarlordAbilityInput::Block);
	TestFalse(TEXT("Block ends on release"), ASC->HasMatchingGameplayTag(WarlordTags::State_Blocking));

	bool bDiedEvent = false;
	Defender->OnHeroDied.AddLambda([&bDiedEvent](AHeroCharacter*, AController*) { bDiedEvent = true; });
	UGameplayStatics::ApplyDamage(Defender, 100000.f, nullptr, Attacker, UDamageType::StaticClass());
	TestTrue(TEXT("Hero dies at zero health"), Defender->IsDead());
	TestTrue(TEXT("Death event fired"), bDiedEvent);
	TestEqual(TEXT("Health floors at zero"), Defender->GetHealth(), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSWarlordAbilityHitTest, "HeroRTS.Warlord.AttackAndShieldBash",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSWarlordAbilityHitTest::RunTest(const FString& Parameters)
{
	WarlordTest::FScopedWorld W;
	AHeroCharacter* Hero = W.SpawnHero(FVector(0, 0, 100), W.SpawnPlayer(0));
	AHeroCharacter* Enemy = W.SpawnHero(FVector(120, 0, 100), W.SpawnPlayer(1));
	if (!TestNotNull(TEXT("Heroes spawned"), Enemy) || !Hero)
	{
		return false;
	}
	const UWarlordCombatSettings& Settings = UWarlordCombatSettings::Get();

	const float Start = Enemy->GetHealth();
	Hero->PressAbilityInput(EWarlordAbilityInput::Attack);
	TestEqual(TEXT("First sword swing lands"), Enemy->GetHealth(), Start - Settings.Age1Weapon.ComboDamage[0], 0.01f);

	Hero->PressAbilityInput(EWarlordAbilityInput::ShieldBash);
	TestTrue(TEXT("Shield Bash stuns"), UWarlordCombatLibrary::IsStunned(Enemy));
	TestEqual(TEXT("Shield Bash damages"), Enemy->GetHealth(),
		Start - Settings.Age1Weapon.ComboDamage[0] - Settings.ShieldBashDamage, 0.01f);

	UAbilitySystemComponent* HeroASC = Hero->GetAbilitySystemComponent();
	TestTrue(TEXT("Shield Bash goes on cooldown"), HeroASC->HasMatchingGameplayTag(WarlordTags::Cooldown_ShieldBash));

	const float BeforeStunnedSwing = Hero->GetHealth();
	Enemy->PressAbilityInput(EWarlordAbilityInput::ShieldBash);
	TestEqual(TEXT("A stunned hero cannot act"), Hero->GetHealth(), BeforeStunnedSwing);

	// Characters without an ability system (army units) are stunned by stopping their movement.
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACharacter* Unit = W.World->SpawnActor<ACharacter>(FVector(0, 500, 100), FRotator::ZeroRotator, Params);
	UWarlordCombatLibrary::ApplyStun(Hero, Unit, 1.f);
	TestTrue(TEXT("Unit is stunned"), UWarlordCombatLibrary::IsStunned(Unit));
	TestTrue(TEXT("Unit cannot move"), Unit->GetCharacterMovement()->MovementMode == MOVE_None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroRTSWarlordWarCryTest, "HeroRTS.Warlord.WarCry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroRTSWarlordWarCryTest::RunTest(const FString& Parameters)
{
	WarlordTest::FScopedWorld W;
	AHeroRTSPlayerState* Mine = W.SpawnPlayer(0, EFactionAge::Age2);
	AHeroCharacter* Hero = W.SpawnHero(FVector(0, 0, 100), Mine);
	if (!TestNotNull(TEXT("Hero spawned"), Hero))
	{
		return false;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.Owner = Mine; // An army unit belongs to its player.
	ACharacter* NearUnit = W.World->SpawnActor<ACharacter>(FVector(300, 0, 100), FRotator::ZeroRotator, Params);
	ACharacter* FarUnit = W.World->SpawnActor<ACharacter>(FVector(100000, 0, 100), FRotator::ZeroRotator, Params);
	Params.Owner = W.SpawnPlayer(1);
	ACharacter* EnemyUnit = W.World->SpawnActor<ACharacter>(FVector(-300, 0, 100), FRotator::ZeroRotator, Params);

	const int32 Buffed = UWarlordAbility_WarCry::BuffFriendlies(Hero, {NearUnit, FarUnit, EnemyUnit, Hero});
	TestEqual(TEXT("Only the nearby friendly unit is buffed"), Buffed, 1);
	TestEqual(TEXT("Buffed unit deals more damage"), UWarlordCombatLibrary::GetOutgoingDamageMultiplier(NearUnit),
		UWarlordCombatSettings::Get().WarCryDamageMultiplier);
	TestEqual(TEXT("Far unit unchanged"), UWarlordCombatLibrary::GetOutgoingDamageMultiplier(FarUnit), 1.f);
	TestEqual(TEXT("Enemy unit unchanged"), UWarlordCombatLibrary::GetOutgoingDamageMultiplier(EnemyUnit), 1.f);

	// An army unit's hits get the War Cry bonus.
	Params.Owner = nullptr;
	AHeroUnit* Soldier = W.World->SpawnActor<AHeroUnit>(FVector(200, 200, 100), FRotator::ZeroRotator, Params);
	if (TestNotNull(TEXT("Army unit spawned"), Soldier))
	{
		Soldier->SetTeamId(Mine->GetTeamId());
		const float Base = Soldier->GetOutgoingDamage();
		UWarlordAbility_WarCry::BuffFriendlies(Hero, {Soldier});
		TestEqual(TEXT("War Cry raises an army unit's damage"), Soldier->GetOutgoingDamage(),
			Base * UWarlordCombatSettings::Get().WarCryDamageMultiplier, 0.01f);
	}

	TestTrue(TEXT("War Cry activates in Age 2"),
		Hero->GetAbilitySystemComponent()->TryActivateAbilityByClass(UWarlordAbility_WarCry::StaticClass()));
	return true;
}

#endif
