#pragma once

#include "CoreMinimal.h"
#include "SmartObjectDefinition.h"

#include "InteractionBehaviorDefinition.generated.h"

class UAnimMontage;
class UContextualAnimSceneAsset;

/**
 * 交互行为定义：挂载在 SmartObjectDefinition 的 Slot 上，
 * 描述该交互点对应的上下文动画场景、双端 Montage、手部 IK Socket 与提示文本。
 */
UCLASS(BlueprintType, EditInlineNew)
class FARBOUND_API UInteractionBehaviorDefinition : public USmartObjectBehaviorDefinition
{
	GENERATED_BODY()

public:

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	TSoftObjectPtr<UContextualAnimSceneAsset> ContextualAnimScene;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	TSoftObjectPtr<UAnimMontage> CharacterMontage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	TSoftObjectPtr<UAnimMontage> ObjectMontage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	FName HandIKSocketName = TEXT("Socket_Handle_R");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	FName HandIKCurveName = TEXT("Interact_RightHand_IK_Alpha");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	FName WarpTargetName = TEXT("InteractSyncPoint");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	FName PrimaryRoleName = TEXT("Locker");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	FName InteractorRoleName = TEXT("Interactor");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	bool bAllowRepeatedUse = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	FText PromptText = NSLOCTEXT("FarboundInteraction", "DefaultPrompt", "打开");
};
