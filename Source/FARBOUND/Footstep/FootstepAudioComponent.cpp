// 脚步音效组件实现。

#include "Footstep/FootstepAudioComponent.h"

#include "Animation/AnimNotifies/AnimNotify.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Physics/PhysicalMaterialWithTags.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundBase.h"

namespace
{
	template <typename ArrayType>
	void AddPath(ArrayType& Array, const FString& Path)
	{
		Array.Add(TSoftObjectPtr<USoundBase>(FSoftObjectPath(Path)));
	}
}

UFootstepAudioComponent::UFootstepAudioComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// 默认（水泥/默认）表面
	FFootstepSoundSet DefaultSet;
	DefaultSet.SurfaceTag = FGameplayTag();
	for (int32 Index = 1; Index <= 6; ++Index)
	{
		AddPath(DefaultSet.LeftSounds, FString::Printf(TEXT("/Game/Audio/Sounds/Footsteps/Lyra_Plyr_Foot_L_%02d.Lyra_Plyr_Foot_L_%02d"), Index, Index));
		AddPath(DefaultSet.RightSounds, FString::Printf(TEXT("/Game/Audio/Sounds/Footsteps/Lyra_Plyr_Foot_R_%02d.Lyra_Plyr_Foot_R_%02d"), Index, Index));
	}
	SoundSets.Add(DefaultSet);

	// 玻璃表面
	FFootstepSoundSet GlassSet;
	GlassSet.SurfaceTag = FGameplayTag::RequestGameplayTag(TEXT("Surface.Glass"), false);
	GlassSet.SurfaceKeyword = TEXT("Glass");
	for (int32 Index = 1; Index <= 4; ++Index)
	{
		AddPath(GlassSet.LeftSounds, FString::Printf(TEXT("/Game/Audio/Sounds/Footsteps/Lyra_Plyr_Foot_Glass_L_%02d.Lyra_Plyr_Foot_Glass_L_%02d"), Index, Index));
		AddPath(GlassSet.RightSounds, FString::Printf(TEXT("/Game/Audio/Sounds/Footsteps/Lyra_Plyr_Foot_Glass_R_%02d.Lyra_Plyr_Foot_Glass_R_%02d"), Index, Index));
	}
	SoundSets.Add(GlassSet);
}

FName UFootstepAudioComponent::ResolveSocketName(bool bLeftFoot) const
{
	return bLeftFoot ? LeftFootSocket : RightFootSocket;
}

const FFootstepSoundSet* UFootstepAudioComponent::FindSoundSet(const FGameplayTagContainer& SurfaceTags, const UPhysicalMaterial* PhysicalMaterial) const
{
	// 1. 优先按物理材质上的 Surface.* Tag 匹配
	for (const FFootstepSoundSet& Set : SoundSets)
	{
		if (Set.SurfaceTag.IsValid() && SurfaceTags.HasTag(Set.SurfaceTag))
		{
			return &Set;
		}
	}

	if (PhysicalMaterial)
	{
		const FString MaterialName = PhysicalMaterial->GetName();

		// 2. 没有 Tag 时按材质名回退（文档 §6.1）
		for (const FFootstepSoundSet& Set : SoundSets)
		{
			if (!Set.SurfaceKeyword.IsNone() && MaterialName.Contains(Set.SurfaceKeyword.ToString()))
			{
				return &Set;
			}
		}

		if (MaterialName.Contains(TEXT("WeakSpot")))
		{
			for (const FFootstepSoundSet& Set : SoundSets)
			{
				if (Set.SurfaceKeyword == FName(TEXT("Glass")))
				{
					return &Set;
				}
			}
		}
	}

	// 3. 默认集合
	return SoundSets.Num() > 0 ? &SoundSets[0] : nullptr;
}

void UFootstepAudioComponent::PlayFootstep(const USkeletalMeshComponent* MeshComponent, const UAnimNotify* Notify)
{
	if (!MeshComponent)
	{
		return;
	}

	const USkeletalMeshComponent* Mesh = MeshComponent;
	const FString NotifyName = Notify ? Notify->GetName() : FString(TEXT("AN_FootPlant"));
	const bool bLeftFoot = !NotifyName.Contains(TEXT("Right"));

	const FName SocketName = ResolveSocketName(bLeftFoot);
	const FVector SocketLocation = Mesh->DoesSocketExist(SocketName)
		? Mesh->GetSocketLocation(SocketName)
		: Mesh->GetComponentLocation();

	const FVector TraceStart = SocketLocation + FVector(0.0f, 0.0f, 10.0f);
	const FVector TraceEnd = SocketLocation - FVector(0.0f, 0.0f, TraceDistance);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(FootstepTrace), false, Mesh->GetOwner());
	QueryParams.bReturnPhysicalMaterial = true;
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, QueryParams);

	const UPhysicalMaterial* PhysicalMaterial = bHit ? Hit.PhysMaterial.Get() : nullptr;
	FGameplayTagContainer SurfaceTags;
	if (const UPhysicalMaterialWithTags* TaggedMaterial = Cast<UPhysicalMaterialWithTags>(PhysicalMaterial))
	{
		SurfaceTags = TaggedMaterial->Tags;
	}

	const FFootstepSoundSet* SoundSet = FindSoundSet(SurfaceTags, PhysicalMaterial);
	const TArray<TSoftObjectPtr<USoundBase>>& SoundArray = (SoundSet && bLeftFoot) ? SoundSet->LeftSounds : (SoundSet ? SoundSet->RightSounds : TArray<TSoftObjectPtr<USoundBase>>());

	if (SoundArray.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Footstep] 没有可用音效"));
		return;
	}

	const int32 RandomIndex = FMath::RandRange(0, SoundArray.Num() - 1);
	USoundBase* Sound = SoundArray[RandomIndex].LoadSynchronous();
	if (!Sound)
	{
		return;
	}

	const float Pitch = 1.0f + FMath::FRandRange(-PitchJitter, PitchJitter);
	UGameplayStatics::PlaySoundAtLocation(this, Sound, Hit.ImpactPoint, VolumeMultiplier, Pitch);

	++FootstepCounter;
	const FString TagText = SurfaceTags.IsEmpty() ? TEXT("None") : SurfaceTags.ToStringSimple();
	UE_LOG(LogTemp, Log, TEXT("[Footstep] #%d foot=%s pm=%s tag=%s hit=%d actor=%s comp=%s loc=%s sound=%s index=%d pitch=%.3f"),
		FootstepCounter,
		bLeftFoot ? TEXT("left") : TEXT("right"),
		*GetNameSafe(PhysicalMaterial),
		*TagText,
		bHit ? 1 : 0,
		*GetNameSafe(Hit.GetActor()),
		*GetNameSafe(Hit.GetComponent()),
		*Hit.ImpactPoint.ToString(),
		*Sound->GetName(),
		RandomIndex,
		Pitch);
}
