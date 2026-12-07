#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "InteractableSmartObjectActor.generated.h"

class UContextualAnimSceneActorComponent;
class USceneComponent;
class USkeletalMeshComponent;
class USmartObjectComponent;

/**
 * 可交互智能对象基类：包含道具骨骼网格、SmartObject 插槽组件与上下文动画参与组件。
 */
UCLASS(Blueprintable)
class FARBOUND_API AInteractableSmartObjectActor : public AActor
{
	GENERATED_BODY()

public:

	AInteractableSmartObjectActor();

	UFUNCTION(BlueprintCallable, Category = "Interaction")
	void ToggleOpenState();

	UFUNCTION(BlueprintPure, Category = "Interaction")
	bool GetHandIKSocketTransform(FName SocketName, FTransform& OutTransform) const;

	UFUNCTION(BlueprintPure, Category = "Interaction")
	USkeletalMeshComponent* GetPropMesh() const { return PropMesh; }

	UFUNCTION(BlueprintPure, Category = "Interaction")
	USmartObjectComponent* GetSmartObjectComponent() const { return SmartObjectComponent; }

	UFUNCTION(BlueprintPure, Category = "Interaction")
	UContextualAnimSceneActorComponent* GetContextualAnimComponent() const { return ContextualAnimComponent; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	bool bIsOpened = false;

protected:

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	TObjectPtr<USkeletalMeshComponent> PropMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	TObjectPtr<USmartObjectComponent> SmartObjectComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	TObjectPtr<UContextualAnimSceneActorComponent> ContextualAnimComponent;
};
