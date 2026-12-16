#include "Art/HeroCharacterArtComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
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
	}
	if (N == TEXT("Worker"))
	{
		Set.Work = Anim(TEXT("Work"));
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
	return Character ? Character->GetMesh() : nullptr;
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
	USkeletalMesh* Model = Art.Mesh.LoadSynchronous();
	if (!Model)
	{
		return false;
	}

	const ACharacter* Character = CastChecked<ACharacter>(GetOwner());
	const float HalfHeight = Character->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	MeshComp->SetSkeletalMesh(Model);
	MeshComp->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -HalfHeight), FRotator(0.f, MeshYaw, 0.f));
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
	const float Speed = GetOwner()->GetVelocity().Size2D();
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
	RefreshTeamColor();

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
	// Same colours as the unit placeholders (HeroUnit.cpp). Unknown team = neutral grey.
	static const FLinearColor Colors[] = {
		FLinearColor(0.1f, 0.35f, 1.f),
		FLinearColor(0.9f, 0.1f, 0.1f),
		FLinearColor(0.1f, 0.8f, 0.2f),
		FLinearColor(0.9f, 0.8f, 0.1f),
	};
	return TeamId < UE_ARRAY_COUNT(Colors) ? Colors[TeamId] : FLinearColor(0.45f, 0.45f, 0.42f);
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
