// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Animation/AnimInstance.h"
#include "GameplayEffectTypes.h"
#include "LyraAnimInstance.generated.h"

class UAbilitySystemComponent;

/**
 * 原生动画状态：由 C++ 每帧计算，用于和 AnimBP 的线程安全更新对拍。
 */
USTRUCT()
struct FNativeAnimState
{
	GENERATED_BODY()

	FVector WorldLocation = FVector::ZeroVector;
	FRotator WorldRotation = FRotator::ZeroRotator;
	FVector WorldVelocity = FVector::ZeroVector;
	FVector LocalVelocity2D = FVector::ZeroVector;
	FVector LocalAcceleration2D = FVector::ZeroVector;

	float DisplacementSinceLastUpdate = 0.0f;
	float DisplacementSpeed = 0.0f;
	float YawDeltaSinceLastUpdate = 0.0f;
	float GroundDistance = -1.0f;
	float AimPitch = 0.0f;
	float AimYaw = 0.0f;

	bool bIsOnGround = true;
	bool bIsFalling = false;
	bool bIsJumping = false;
	bool bIsCrouching = false;
	bool bHasVelocity = false;
	bool bHasAcceleration = false;
};

/**
 * ULyraAnimInstance
 *
 *	The base game animation instance class used by this project.
 */
UCLASS(Config = Game)
class LYRAGAME_API ULyraAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:

	ULyraAnimInstance(const FObjectInitializer& ObjectInitializer);

	virtual void InitializeWithAbilitySystem(UAbilitySystemComponent* ASC);

	// 阶段 B：原生状态层
	virtual void NativeThreadSafeUpdateAnimation(float DeltaSeconds) override;

	const FNativeAnimState& GetNativeAnimState() const { return NativeState; }

	UFUNCTION(BlueprintCallable, Category = "Interaction|IK")
	void SetInteractRightHandIK(bool bInEnabled, const FVector& InWorldLocation, const FVector& InJointTargetWorldLocation, float InAlpha);

	UFUNCTION(BlueprintCallable, Category = "Interaction|IK")
	void ClearInteractRightHandIK();

protected:

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif // WITH_EDITOR

	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** 计算原生状态 */
	void UpdateNativeAnimState(float DeltaSeconds);

	/** 与 AnimBP 同名变量逐帧对拍，差异写到 [CompareAnim] */
	void CompareWithBlueprint();

	/** 接管模式：把原生状态写回 AnimBP 的同名变量 */
	void MirrorNativeStateToBlueprint();

	bool ReadBlueprintVector(const FName& PropertyName, FVector& OutValue) const;
	bool ReadBlueprintRotator(const FName& PropertyName, FRotator& OutValue) const;
	bool ReadBlueprintBool(const FName& PropertyName, bool& OutValue) const;
	bool ReadBlueprintFloat(const FName& PropertyName, float& OutValue) const;

	bool WriteBlueprintVector(const FName& PropertyName, const FVector& Value);
	bool WriteBlueprintFloat(const FName& PropertyName, float Value);
	bool WriteBlueprintBool(const FName& PropertyName, bool bValue);

protected:

	// Gameplay tags that can be mapped to blueprint variables. The variables will automatically update as the tags are added or removed.
	// These should be used instead of manually querying for the gameplay tags.
	UPROPERTY(EditDefaultsOnly, Category = "GameplayTags")
	FGameplayTagBlueprintPropertyMap GameplayTagPropertyMap;

	UPROPERTY(BlueprintReadOnly, Category = "Character State Data")
	float GroundDistance = -1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction|IK")
	bool bInteractRightHandIKEnabled = false;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction|IK")
	float InteractRightHandIKAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction|IK")
	FVector InteractRightHandIKLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction|IK")
	FVector InteractRightHandJointTargetLocation = FVector::ZeroVector;

	//~ 原生状态层数据
	FNativeAnimState NativeState;

	FVector LastWorldLocation = FVector::ZeroVector;
	FRotator LastWorldRotation = FRotator::ZeroRotator;
	bool bHasLastTransform = false;

	int32 ProbeFrameCounter = 0;
	int32 CompareFrameCounter = 0;
	int32 CompareDiffCount = 0;

	// NativeThreadSafeUpdateAnimation 比 BP 的线程安全更新先执行，
	// 因此读到的 BP 值其实是上一帧的；对拍统一拿上一帧的原生状态来比。
	bool bHasPrevNativeState = false;
	FNativeAnimState PrevNativeState;

	// 接管 UpdateCharacterStateData 用的边沿检测状态
	bool bWasCrouchingLastUpdate = false;
};
