// 脚步音效组件：按脚底物理材质的表面 Tag 选择音效并播放。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"

#include "FootstepAudioComponent.generated.h"

class UAnimNotify;
class USkeletalMeshComponent;
class USoundBase;

USTRUCT(BlueprintType)
struct FFootstepSoundSet
{
	GENERATED_BODY()

	/** 表面 Tag，例如 Surface.Glass；为空表示默认集合 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	FGameplayTag SurfaceTag;

	/** 没有 Tag 时的材质名关键字匹配，例如 Glass */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	FName SurfaceKeyword;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	TArray<TSoftObjectPtr<USoundBase>> LeftSounds;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	TArray<TSoftObjectPtr<USoundBase>> RightSounds;
};

UCLASS(ClassGroup = (Farbound), meta = (BlueprintSpawnableComponent))
class FARBOUND_API UFootstepAudioComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UFootstepAudioComponent();

	/** 由 AnimNotify 调用：播放一次落脚声 */
	UFUNCTION(BlueprintCallable, Category = "Footstep")
	void PlayFootstep(const USkeletalMeshComponent* MeshComponent, const UAnimNotify* Notify);

protected:

	const FFootstepSoundSet* FindSoundSet(const FGameplayTagContainer& SurfaceTags, const UPhysicalMaterial* PhysicalMaterial) const;

	FName ResolveSocketName(bool bLeftFoot) const;

	UPROPERTY(EditAnywhere, Category = "Footstep")
	TArray<FFootstepSoundSet> SoundSets;

	/** 从脚部 Socket 向下探测的距离 */
	UPROPERTY(EditAnywhere, Category = "Footstep")
	float TraceDistance = 60.0f;

	UPROPERTY(EditAnywhere, Category = "Footstep")
	FName LeftFootSocket = TEXT("foot_l");

	UPROPERTY(EditAnywhere, Category = "Footstep")
	FName RightFootSocket = TEXT("foot_r");

	/** 每个表面默认音量与音高抖动范围 */
	UPROPERTY(EditAnywhere, Category = "Footstep")
	float VolumeMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Footstep")
	float PitchJitter = 0.06f;

	UPROPERTY(Transient)
	int32 FootstepCounter = 0;
};
