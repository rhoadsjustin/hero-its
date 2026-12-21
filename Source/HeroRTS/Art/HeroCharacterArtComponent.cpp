#include "Art/HeroCharacterArtComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Game/HeroRTSPlayerState.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ReferenceSkeleton.h"
#include "Units/UnitTeams.h"

namespace HeroArt
{
	const FName TeamSlot(TEXT("Team"));
	const FName ColorParam(TEXT("Color"));

	template <typename T>
	TSoftObjectPtr<T> Asset(const FString& Folder, const FString& Name)
	{
		return TSoftObjectPtr<T>(FSoftObjectPath(FString::Printf(TEXT("%s/%s.%s"), *Folder, *Name, *Name)));
	}
}

FHeroCharacterArtSet FHeroCharacterArtSet::ForCharacter(const TCHAR* Name)
{
	// Assets come from scripts/cloud/import-art.sh: /Game/Art/Characters/<Name>/SK_<Name>, A_<Name>_<Anim>.
	const FString Folder = FString::Printf(TEXT("/Game/Art/Characters/%s"), Name);
	auto Anim = [&Folder, Name](const TCHAR* Clip)
	{
		return HeroArt::Asset<UAnimSequence>(Folder, FString::Printf(TEXT("A_%s_%s"), Name, Clip));
	};
	// Suffix "" for the plain mesh, else e.g. "_A2" (age 2 gear) or "_A2_V3" (its third head).
	auto Meshes = [&Folder, Name](const TCHAR* AgeSuffix, int32 FirstVariant, int32 NumVariants)
	{
		TArray<TSoftObjectPtr<USkeletalMesh>> List;
		for (int32 Variant = FirstVariant; Variant <= NumVariants; ++Variant)
		{
			const FString VariantSuffix = Variant > 1 ? FString::Printf(TEXT("_V%d"), Variant) : FString();
			List.Add(HeroArt::Asset<USkeletalMesh>(Folder, FString::Printf(TEXT("SK_%s%s%s"), Name, AgeSuffix, *VariantSuffix)));
		}
		return List;
	};

	FHeroCharacterArtSet Set;
	Set.Mesh = HeroArt::Asset<USkeletalMesh>(Folder, FString::Printf(TEXT("SK_%s"), Name));
	Set.Idle = Anim(TEXT("Idle"));
	Set.Walk = Anim(TEXT("Walk"));
	Set.Death = Anim(TEXT("Death"));
	const FString N(Name);
	if (N == TEXT("Warlord") || N == TEXT("Soldier"))
	{
		Set.Attack = Anim(TEXT("Attack"));
	}
	if (N == TEXT("Warlord"))
	{
		Set.Bash = Anim(TEXT("Bash"));
		Set.WarCry = Anim(TEXT("WarCry"));
		Set.Age2Meshes = Meshes(TEXT("_A2"), 1, 1);
		Set.Age3Meshes = Meshes(TEXT("_A3"), 1, 1);
	}
	if (N == TEXT("Soldier"))
	{
		// Three head variants per troop type, and Age 2 gear (mail, steel helm with a plume).
		Set.Age1Variants = Meshes(TEXT(""), 2, 3);
		Set.Age2Meshes = Meshes(TEXT("_A2"), 1, 3);
	}
	if (N == TEXT("Worker"))
	{
		Set.Work = Anim(TEXT("Work"));
		Set.Age1Variants = Meshes(TEXT(""), 2, 3);
	}
	return Set;
}

UHeroCharacterArtComponent::UHeroCharacterArtComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UHeroCharacterArtComponent::AddPlaceholder(UPrimitiveComponent* Placeholder)
{
	if (Placeholder)
	{
		Placeholders.AddUnique(Placeholder);
	}
}

USkeletalMeshComponent* UHeroCharacterArtComponent::GetOwnerMesh() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (Character)
	{
		return Character->GetMesh();
	}
	return GetOwner() ? GetOwner()->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
}

bool UHeroCharacterArtComponent::ApplyArt()
{
	if (bApplied)
	{
		return true;
	}
	USkeletalMeshComponent* MeshComp = GetOwnerMesh();
	if (!MeshComp || HasAnyFlags(RF_ClassDefaultObject) || Art.Mesh.IsNull()
		|| (GetWorld() && GetWorld()->GetNetMode() == NM_DedicatedServer))
	{
		return false;
	}
	USkeletalMesh* Model = LoadMeshForAge(ArtAge);
	if (!Model)
	{
		return false;
	}

	MeshComp->SetSkeletalMesh(Model);
	if (const ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		const float HalfHeight = Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
		MeshComp->SetRelativeLocation(FVector(0.f, 0.f, -HalfHeight));
	}
	MeshComp->SetRelativeRotation(FRotator(0.f, MeshYaw, 0.f));
	MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComp->SetVisibility(true);
	MeshComp->SetHiddenInGame(false);
	// Keep animating when off screen so one-shot timings stay honest; models are tiny anyway.
	MeshComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	for (UPrimitiveComponent* Placeholder : Placeholders)
	{
		if (Placeholder)
		{
			Placeholder->SetHiddenInGame(true);
			Placeholder->SetVisibility(false);
		}
	}
	bApplied = true;
	LastTeam = 254;
	return true;
}

bool UHeroCharacterArtComponent::AttachToBone(USceneComponent* Component, FName Bone)
{
	USkeletalMeshComponent* MeshComp = GetOwnerMesh();
	const USkeletalMesh* Model = MeshComp ? MeshComp->GetSkeletalMeshAsset() : nullptr;
	if (!Component || !bApplied || !Model)
	{
		return false;
	}
	const FReferenceSkeleton& Ref = Model->GetRefSkeleton();
	const int32 BoneIndex = Ref.FindBoneIndex(Bone);
	if (BoneIndex == INDEX_NONE)
	{
		return false;
	}

	// The bone's rest transform in mesh space; the attached mesh was modeled unrotated at its head.
	FTransform BoneRest = FTransform::Identity;
	for (int32 Index = BoneIndex; Index != INDEX_NONE; Index = Ref.GetParentIndex(Index))
	{
		BoneRest = BoneRest * Ref.GetRefBonePose()[Index];
	}
	const FTransform Modeled(FQuat::Identity, BoneRest.GetLocation());
	Component->AttachToComponent(MeshComp, FAttachmentTransformRules::KeepRelativeTransform, Bone);
	Component->SetRelativeTransform(Modeled.GetRelativeTransform(BoneRest));
	LastTeam = 254; // re-tint: the attached mesh may be new
	return true;
}

int32 UHeroCharacterArtComponent::GetVariantIndex() const
{
	// Cosmetic only: a stable pick per actor so a squad doesn't look cloned.
	return GetOwner() ? static_cast<int32>(GetTypeHash(GetOwner()->GetFName()) % 9973u) : 0;
}

USkeletalMesh* UHeroCharacterArtComponent::LoadMeshForAge(EFactionAge Age) const
{
	auto Pick = [this](const TArray<TSoftObjectPtr<USkeletalMesh>>& List) -> USkeletalMesh*
	{
		if (List.Num() == 0)
		{
			return nullptr;
		}
		USkeletalMesh* Mesh = List[GetVariantIndex() % List.Num()].LoadSynchronous();
		return Mesh ? Mesh : List[0].LoadSynchronous();
	};
	if (Age >= EFactionAge::Age3)
	{
		if (USkeletalMesh* Mesh = Pick(Art.Age3Meshes))
		{
			return Mesh;
		}
	}
	if (Age >= EFactionAge::Age2)
	{
		if (USkeletalMesh* Mesh = Pick(Art.Age2Meshes))
		{
			return Mesh;
		}
	}
	TArray<TSoftObjectPtr<USkeletalMesh>> Age1;
	if (!Art.Mesh.IsNull())
	{
		Age1.Add(Art.Mesh);
	}
	Age1.Append(Art.Age1Variants);
	return Pick(Age1);
}

void UHeroCharacterArtComponent::SetAge(EFactionAge Age)
{
	if (Age == ArtAge)
	{
		return;
	}
	ArtAge = Age;
	USkeletalMeshComponent* MeshComp = GetOwnerMesh();
	if (!bApplied || !MeshComp)
	{
		return; // ApplyArt picks up ArtAge
	}
	USkeletalMesh* Model = LoadMeshForAge(Age);
	if (Model && Model != MeshComp->GetSkeletalMeshAsset())
	{
		// Same skeleton, so bone attachments (weapons) stay put; replay the current clip.
		MeshComp->SetSkeletalMesh(Model, false);
		CurrentAnim = nullptr;
		LastTeam = 254;
	}
}

void UHeroCharacterArtComponent::RefreshAge()
{
	AActor* Owner = GetOwner();
	const AHeroRTSPlayerState* PlayerState = nullptr;
	if (const APawn* Pawn = Cast<APawn>(Owner))
	{
		PlayerState = Pawn->GetPlayerState<AHeroRTSPlayerState>();
	}
	if (!PlayerState && Owner)
	{
		static const FName OwningPlayerName(TEXT("OwningPlayer"));
		if (const FObjectPropertyBase* Prop = FindFProperty<FObjectPropertyBase>(Owner->GetClass(), OwningPlayerName))
		{
			PlayerState = Cast<AHeroRTSPlayerState>(Prop->GetObjectPropertyValue_InContainer(Owner));
		}
	}
	if (PlayerState)
	{
		SetAge(PlayerState->GetFactionAge());
	}
}

void UHeroCharacterArtComponent::PlayAction(EHeroArtAction Action)
{
	const TSoftObjectPtr<UAnimSequence>* Clip = nullptr;
	switch (Action)
	{
	case EHeroArtAction::Attack: Clip = &Art.Attack; break;
	case EHeroArtAction::Bash: Clip = &Art.Bash; break;
	case EHeroArtAction::WarCry: Clip = &Art.WarCry; break;
	}
	UAnimSequence* Anim = Clip && !Clip->IsNull() ? Clip->LoadSynchronous() : nullptr;
	if (!Anim || bDead)
	{
		return;
	}
	ActionAnim = Anim;
	ActionTimeLeft = Anim->GetPlayLength();
	CurrentAnim = nullptr; // restart even if the same clip is playing
}

void UHeroCharacterArtComponent::BeginPlay()
{
	Super::BeginPlay();
	ApplyArt();
}

UAnimSequence* UHeroCharacterArtComponent::PickAnimation(bool& bOutLoop, float& OutRate)
{
	bOutLoop = true;
	OutRate = 1.f;
	if (bDead)
	{
		bOutLoop = false;
		return Art.Death.LoadSynchronous();
	}
	if (ActionTimeLeft > 0.f && ActionAnim)
	{
		bOutLoop = false;
		return ActionAnim;
	}
	const float Speed = MeasuredSpeed;
	if (Speed > 15.f && !Art.Walk.IsNull())
	{
		OutRate = FMath::Clamp(Speed / WalkAnimSpeed, 0.5f, 2.5f);
		return Art.Walk.LoadSynchronous();
	}
	if (bWorking && !Art.Work.IsNull())
	{
		return Art.Work.LoadSynchronous();
	}
	return Art.Idle.LoadSynchronous();
}

void UHeroCharacterArtComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bApplied)
	{
		return;
	}
	ActionTimeLeft = FMath::Max(0.f, ActionTimeLeft - DeltaTime);
	if (bFollowOwnerAge)
	{
		RefreshAge();
	}
	RefreshTeamColor();

	// Actors moved by hand (the enemy hero) have no velocity, so theirs comes from how far they got.
	const FVector Here = GetOwner()->GetActorLocation();
	MeasuredSpeed = GetOwner()->IsA<ACharacter>() ? GetOwner()->GetVelocity().Size2D()
		: DeltaTime > 0.f && bHasLastLocation ? FVector::Dist2D(Here, LastLocation) / DeltaTime : 0.f;
	LastLocation = Here;
	bHasLastLocation = true;

	USkeletalMeshComponent* MeshComp = GetOwnerMesh();
	bool bLoop = true;
	float Rate = 1.f;
	UAnimSequence* Wanted = PickAnimation(bLoop, Rate);
	if (!MeshComp || !Wanted)
	{
		return;
	}
	if (Wanted != CurrentAnim)
	{
		CurrentAnim = Wanted;
		MeshComp->PlayAnimation(Wanted, bLoop);
	}
	MeshComp->SetPlayRate(Rate);
}

void UHeroCharacterArtComponent::RefreshTeamColor()
{
	uint8 Team = HeroRTSTeams::GetTeamOf(GetOwner());
	if (Team == HeroRTSTeams::NoTeam)
	{
		// Workers keep their team in a plain TeamId byte rather than the team interface.
		static const FName TeamIdName(TEXT("TeamId"));
		if (const FByteProperty* Prop = FindFProperty<FByteProperty>(GetOwner()->GetClass(), TeamIdName))
		{
			Team = Prop->GetPropertyValue_InContainer(GetOwner());
		}
	}
	if (Team != LastTeam)
	{
		LastTeam = Team;
		SetTeamColor(TeamColor(Team));
	}
}

void UHeroCharacterArtComponent::SetTeamColor(const FLinearColor& Color)
{
	USkeletalMeshComponent* MeshComp = GetOwnerMesh();
	if (!MeshComp)
	{
		return;
	}
	ApplyTeamColor(MeshComp, Color);
	TArray<USceneComponent*> Children;
	MeshComp->GetChildrenComponents(true, Children);
	for (USceneComponent* Child : Children)
	{
		ApplyTeamColor(Cast<UMeshComponent>(Child), Color);
	}
}

FLinearColor UHeroCharacterArtComponent::TeamColor(uint8 TeamId)
{
	// The art style guide's team colours (sRGB, converted to linear here); same list as
	// TEAM_COLOURS in Art/Blender/style.py. Unknown team = neutral grey. The unit placeholders
	// (HeroUnit.cpp) use these too.
	static const FLinearColor Colors[] = {
		FLinearColor(FColor(0x2D, 0x6B, 0xE0)), // blue
		FLinearColor(FColor(0xD8, 0x35, 0x2A)), // red
		FLinearColor(FColor(0x2F, 0xA8, 0x4F)), // green
		FLinearColor(FColor(0x8E, 0x4F, 0xD6)), // purple
	};
	return TeamId < UE_ARRAY_COUNT(Colors) ? Colors[TeamId] : FLinearColor(FColor(0x77, 0x75, 0x6F));
}

void UHeroCharacterArtComponent::ApplyTeamColor(UMeshComponent* Mesh, const FLinearColor& Color)
{
	if (!Mesh)
	{
		return;
	}
	const TArray<FName> Slots = Mesh->GetMaterialSlotNames();
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		if (Slots[Index] != HeroArt::TeamSlot)
		{
			continue;
		}
		UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Index));
		if (!Dynamic)
		{
			Dynamic = Mesh->CreateDynamicMaterialInstance(Index);
		}
		if (Dynamic)
		{
			Dynamic->SetVectorParameterValue(HeroArt::ColorParam, Color);
		}
	}
}
