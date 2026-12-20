#include "Misc/AutomationTest.h"
#include "Abilities/WarlordCombatSettings.h"
#include "Animation/AnimSequence.h"
#include "Art/HeroCharacterArtComponent.h"
#include "Buildings/HeroBarracks.h"
#include "Buildings/HeroTower.h"
#include "Buildings/HeroTownHall.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "ReferenceSkeleton.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroArtCharacterAssetsTest, "HeroRTS.Art.CharacterAssetsLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroArtCharacterAssetsTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Name : {TEXT("Warlord"), TEXT("Soldier"), TEXT("Worker")})
	{
		const FHeroCharacterArtSet Set = FHeroCharacterArtSet::ForCharacter(Name);
		USkeletalMesh* Mesh = Set.Mesh.LoadSynchronous();
		if (!TestNotNull(FString::Printf(TEXT("%s mesh"), Name), Mesh))
		{
			continue;
		}
		// Roughly human sized, in centimetres (catches a metres-vs-centimetres import). The style
		// guide's heights are 1.5-2.2 m; hats, helms, horns and crests add up to about 0.5 m.
		// Every age and head variant must share the plain mesh's skeleton, or the clips won't play.
		TArray<TSoftObjectPtr<USkeletalMesh>> All = {Set.Mesh};
		All.Append(Set.Age1Variants);
		All.Append(Set.Age2Meshes);
		All.Append(Set.Age3Meshes);
		for (const TSoftObjectPtr<USkeletalMesh>& Look : All)
		{
			USkeletalMesh* LookMesh = Look.LoadSynchronous();
			if (!TestNotNull(FString::Printf(TEXT("%s loads"), *Look.ToString()), LookMesh))
			{
				continue;
			}
			const float Height = LookMesh->GetImportedBounds().BoxExtent.Z * 2.f;
			TestTrue(FString::Printf(TEXT("%s is 1.3-2.8 m tall (%.0f cm)"), *LookMesh->GetName(), Height), Height > 130.f && Height < 280.f);
			TestTrue(FString::Printf(TEXT("%s uses %s's skeleton"), *LookMesh->GetName(), Name), LookMesh->GetSkeleton() == Mesh->GetSkeleton());
		}
		for (const TSoftObjectPtr<UAnimSequence>* Clip : {&Set.Idle, &Set.Walk, &Set.Death, &Set.Attack, &Set.Bash, &Set.WarCry, &Set.Work})
		{
			if (!Clip->IsNull())
			{
				UAnimSequence* Anim = Clip->LoadSynchronous();
				TestNotNull(FString::Printf(TEXT("%s loads"), *Clip->ToString()), Anim);
				if (Anim)
				{
					TestTrue(FString::Printf(TEXT("%s uses %s's skeleton"), *Clip->ToString(), Name), Anim->GetSkeleton() == Mesh->GetSkeleton());
				}
			}
		}
		if (FCString::Strcmp(Name, TEXT("Warlord")) == 0)
		{
			const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
			TestTrue(TEXT("Warlord has a weapon_r bone"), Ref.FindBoneIndex(TEXT("weapon_r")) != INDEX_NONE);
			TestTrue(TEXT("Warlord has a shield_l bone"), Ref.FindBoneIndex(TEXT("shield_l")) != INDEX_NONE);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeroArtWeaponsAndBuildingsTest, "HeroRTS.Art.WeaponAndBuildingMeshesLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHeroArtWeaponsAndBuildingsTest::RunTest(const FString& Parameters)
{
	const UWarlordCombatSettings& Combat = UWarlordCombatSettings::Get();
	for (EFactionAge Age : {EFactionAge::Age1, EFactionAge::Age2})
	{
		const FWarlordWeaponStats& Weapon = Combat.GetWeaponForAge(Age);
		TestNotNull(TEXT("weapon mesh"), Weapon.WeaponMesh.LoadSynchronous());
		TestNotNull(TEXT("shield mesh"), Weapon.ShieldMesh.LoadSynchronous());
	}
	TestNotNull(TEXT("warhammer mesh"), Combat.GetWeaponForAge(EFactionAge::Age3).WeaponMesh.LoadSynchronous());

	// Building art comes from config and must fit its footprint (a little overhang is fine).
	for (UClass* Class : {AHeroTownHall::StaticClass(), AHeroBarracks::StaticClass(), AHeroTower::StaticClass()})
	{
		const FVector Extent = AHeroBuilding::GetFootprintOf(Class);
		FProperty* Prop = Class->FindPropertyByName(TEXT("ArtMesh"));
		const TSoftObjectPtr<UStaticMesh>* Art = Prop ? Prop->ContainerPtrToValuePtr<TSoftObjectPtr<UStaticMesh>>(Class->GetDefaultObject()) : nullptr;
		UStaticMesh* Mesh = Art ? Art->LoadSynchronous() : nullptr;
		if (!TestNotNull(FString::Printf(TEXT("%s art mesh"), *Class->GetName()), Mesh))
		{
			continue;
		}
		const FBox Bounds = Mesh->GetBoundingBox();
		TestTrue(FString::Printf(TEXT("%s sits on the ground"), *Class->GetName()), FMath::Abs(Bounds.Min.Z) < 1.f);
		TestTrue(FString::Printf(TEXT("%s fits its footprint"), *Class->GetName()),
			Bounds.Max.X <= Extent.X * 1.25f && Bounds.Max.Y <= Extent.Y * 1.25f
			&& -Bounds.Min.X <= Extent.X * 1.25f && -Bounds.Min.Y <= Extent.Y * 1.25f);
	}
	return true;
}

#endif
