// C++ 脚步 Notify 实现。

#include "Footstep/FootstepNotify.h"

#include "Components/SkeletalMeshComponent.h"
#include "Footstep/FootstepAudioComponent.h"
#include "GameFramework/Actor.h"

void UFootstepNotify::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (!MeshComp)
	{
		return;
	}

	AActor* Owner = MeshComp->GetOwner();
	if (!Owner)
	{
		return;
	}

	if (UFootstepAudioComponent* FootstepComponent = Owner->FindComponentByClass<UFootstepAudioComponent>())
	{
		FootstepComponent->PlayFootstep(MeshComp, this);
	}
}

FString UFootstepNotify::GetNotifyName_Implementation() const
{
	return TEXT("Footstep");
}
