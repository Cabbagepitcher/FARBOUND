// Copyright Epic Games, Inc. All Rights Reserved.

#include "Animation/LyraAnimInstance.h"
#include "AbilitySystemGlobals.h"
#include "Character/LyraCharacterMovementComponent.h"
#include "GameFramework/Actor.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(LyraAnimInstance)


ULyraAnimInstance::ULyraAnimInstance(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void ULyraAnimInstance::InitializeWithAbilitySystem(UAbilitySystemComponent* ASC)
{
	check(ASC);

	GameplayTagPropertyMap.Initialize(this, ASC);
}

#if WITH_EDITOR
EDataValidationResult ULyraAnimInstance::IsDataValid(FDataValidationContext& Context) const
{
	Super::IsDataValid(Context);

	GameplayTagPropertyMap.IsDataValid(this, Context);

	return ((Context.GetNumErrors() > 0) ? EDataValidationResult::Invalid : EDataValidationResult::Valid);
}
#endif // WITH_EDITOR

void ULyraAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	if (AActor* OwningActor = GetOwningActor())
	{
		if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(OwningActor))
		{
			InitializeWithAbilitySystem(ASC);
		}
	}
}

void ULyraAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	// 兼容层：不依赖具体的 ALyraCharacter，直接从拥有者身上找 Lyra 移动组件。
	const AActor* OwningActor = GetOwningActor();
	if (!OwningActor)
	{
		return;
	}

	if (const ULyraCharacterMovementComponent* CharMoveComp = OwningActor->FindComponentByClass<ULyraCharacterMovementComponent>())
	{
		const FLyraCharacterGroundInfo& GroundInfo = const_cast<ULyraCharacterMovementComponent*>(CharMoveComp)->GetGroundInfo();
		GroundDistance = GroundInfo.GroundDistance;
	}
}
