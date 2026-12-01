// C++ 脚步 Notify：把 Lyra 序列上的 AN_FootPlant_Left/Right 蓝图 Notify 重挂到这里，
// 由 UFootstepAudioComponent 负责具体探测与播放。

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"

#include "FootstepNotify.generated.h"

UCLASS(meta = (DisplayName = "Footstep"))
class FARBOUND_API UFootstepNotify : public UAnimNotify
{
	GENERATED_BODY()

public:

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;

	virtual FString GetNotifyName_Implementation() const override;
};
