#include "Interaction/InteractableSmartObjectActor.h"

#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "ContextualAnimSceneActorComponent.h"
#include "SmartObjectComponent.h"

AInteractableSmartObjectActor::AInteractableSmartObjectActor()
{
	PrimaryActorTick.bCanEverTick = false;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	PropMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("PropMesh"));
	PropMesh->SetupAttachment(RootScene);

	SmartObjectComponent = CreateDefaultSubobject<USmartObjectComponent>(TEXT("SmartObjectComponent"));
	SmartObjectComponent->SetupAttachment(RootScene);

	ContextualAnimComponent = CreateDefaultSubobject<UContextualAnimSceneActorComponent>(TEXT("ContextualAnimComponent"));
}

void AInteractableSmartObjectActor::ToggleOpenState()
{
	bIsOpened = !bIsOpened;
}

bool AInteractableSmartObjectActor::GetHandIKSocketTransform(FName SocketName, FTransform& OutTransform) const
{
	if (!PropMesh || SocketName.IsNone() || !PropMesh->DoesSocketExist(SocketName))
	{
		return false;
	}

	OutTransform = PropMesh->GetSocketTransform(SocketName, RTS_World);
	return true;
}
