// Copyright Epic Games, Inc. All Rights Reserved.

#include "Animation/LyraAnimInstance.h"

#include "AbilitySystemGlobals.h"
#include "Character/LyraCharacterMovementComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UnrealType.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(LyraAnimInstance)

static TAutoConsoleVariable<int32> CVarLyraAnimCompareAnimState(
	TEXT("LyraAnim.CompareAnimState"),
	0,
	TEXT("1 = 每帧对比 C++ 原生动画状态与 AnimBP 里的同名变量，差异输出到 [CompareAnim]。"),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarLyraAnimProbe(
	TEXT("LyraAnim.Probe"),
	1,
	TEXT("1 = 每 60 帧输出一次原生动画状态（[AnimProbe3]）。"),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarLyraAnimNativeAnimState(
	TEXT("LyraAnim.NativeAnimState"),
	0,
	TEXT("1 = 接管模式：把 C++ 原生状态写回 AnimBP 同名变量（需先 bypass 对应的 BP 更新函数）。"),
	ECVF_Default);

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

void ULyraAnimInstance::SetInteractRightHandIK(bool bInEnabled, const FVector& InWorldLocation, const FVector& InJointTargetWorldLocation, float InAlpha)
{
	bInteractRightHandIKEnabled = bInEnabled;
	InteractRightHandIKLocation = InWorldLocation;
	InteractRightHandJointTargetLocation = InJointTargetWorldLocation;
	InteractRightHandIKAlpha = FMath::Clamp(InAlpha, 0.0f, 1.0f);
}

void ULyraAnimInstance::ClearInteractRightHandIK()
{
	bInteractRightHandIKEnabled = false;
	InteractRightHandIKAlpha = 0.0f;
	InteractRightHandIKLocation = FVector::ZeroVector;
	InteractRightHandJointTargetLocation = FVector::ZeroVector;
}

void ULyraAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	ClearInteractRightHandIK();
	bHasLastTransform = false;
	NativeState = FNativeAnimState();

	if (AActor* OwningActor = GetOwningActor())
	{
		if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(OwningActor))
		{
			InitializeWithAbilitySystem(ASC);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[AnimProbe] NativeInitializeAnimation 完成，Owner=%s"), *GetNameSafe(GetOwningActor()));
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

void ULyraAnimInstance::NativeThreadSafeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeThreadSafeUpdateAnimation(DeltaSeconds);

	UpdateNativeAnimState(DeltaSeconds);

	if (CVarLyraAnimCompareAnimState.GetValueOnAnyThread() != 0)
	{
		CompareWithBlueprint();
	}

	if (CVarLyraAnimNativeAnimState.GetValueOnAnyThread() != 0)
	{
		MirrorNativeStateToBlueprint();
	}

	if (CVarLyraAnimProbe.GetValueOnAnyThread() != 0 && (++ProbeFrameCounter % 60) == 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[AnimProbe3] Speed=%.1f LocalVel2D=(%.1f,%.1f) Ground=%.1f OnGround=%d Crouch=%d Falling=%d Jumping=%d AimPitch=%.1f AimYaw=%.1f"),
			NativeState.WorldVelocity.Size2D(),
			NativeState.LocalVelocity2D.X, NativeState.LocalVelocity2D.Y,
			NativeState.GroundDistance,
			NativeState.bIsOnGround ? 1 : 0,
			NativeState.bIsCrouching ? 1 : 0,
			NativeState.bIsFalling ? 1 : 0,
			NativeState.bIsJumping ? 1 : 0,
			NativeState.AimPitch,
			NativeState.AimYaw);
	}
}

void ULyraAnimInstance::UpdateNativeAnimState(float DeltaSeconds)
{
	const AActor* OwningActor = GetOwningActor();
	if (!OwningActor)
	{
		return;
	}

	// 保存上一帧结果，供对拍时与滞后一帧的 BP 值对齐。
	PrevNativeState = NativeState;

	const FVector NewLocation = OwningActor->GetActorLocation();
	const FRotator NewRotation = OwningActor->GetActorRotation();
	NativeState.WorldLocation = NewLocation;
	NativeState.WorldRotation = NewRotation;
	NativeState.WorldVelocity = OwningActor->GetVelocity();

	NativeState.LocalVelocity2D = NewRotation.UnrotateVector(NativeState.WorldVelocity);
	NativeState.LocalVelocity2D.Z = 0.0f;

	const UCharacterMovementComponent* MoveComp = OwningActor->FindComponentByClass<UCharacterMovementComponent>();
	if (MoveComp)
	{
		NativeState.LocalAcceleration2D = NewRotation.UnrotateVector(MoveComp->GetCurrentAcceleration());
		NativeState.LocalAcceleration2D.Z = 0.0f;

		NativeState.bIsOnGround = MoveComp->IsMovingOnGround();
		NativeState.bIsFalling = MoveComp->IsFalling();
		NativeState.bIsCrouching = MoveComp->IsCrouching();
	}
	NativeState.bIsJumping = NativeState.bIsFalling && NativeState.WorldVelocity.Z > 0.0f;

	NativeState.bHasVelocity = NativeState.LocalVelocity2D.SizeSquared() > KINDA_SMALL_NUMBER;
	NativeState.bHasAcceleration = NativeState.LocalAcceleration2D.SizeSquared() > KINDA_SMALL_NUMBER;

	if (const ULyraCharacterMovementComponent* LyraMove = Cast<ULyraCharacterMovementComponent>(MoveComp))
	{
		NativeState.GroundDistance = const_cast<ULyraCharacterMovementComponent*>(LyraMove)->GetGroundInfo().GroundDistance;
	}

	if (bHasLastTransform && DeltaSeconds > KINDA_SMALL_NUMBER)
	{
		const FVector DeltaLocation = NewLocation - LastWorldLocation;
		NativeState.DisplacementSinceLastUpdate = DeltaLocation.Size2D();
		NativeState.DisplacementSpeed = NativeState.DisplacementSinceLastUpdate / DeltaSeconds;

		const float YawDelta = FRotator::NormalizeAxis(NewRotation.Yaw - LastWorldRotation.Yaw);
		NativeState.YawDeltaSinceLastUpdate = YawDelta / DeltaSeconds;
	}
	else
	{
		NativeState.DisplacementSinceLastUpdate = 0.0f;
		NativeState.DisplacementSpeed = 0.0f;
		NativeState.YawDeltaSinceLastUpdate = 0.0f;
		bHasLastTransform = true;
	}

	if (const APawn* OwnerPawn = Cast<APawn>(OwningActor))
	{
		const FRotator ControlRotation = OwnerPawn->GetControlRotation();

		// ControlRotation 的 Pitch 走的是 ClampAxis（0~360），必须归一化到 -180~180，
		// 否则鼠标一动就会出现 329 这样的值，动画层会把角色头向上翻。
		NativeState.AimPitch = FMath::Clamp(FRotator::NormalizeAxis(ControlRotation.Pitch), -89.9f, 89.9f);
		NativeState.AimYaw = FRotator::NormalizeAxis(ControlRotation.Yaw - NewRotation.Yaw);
	}

	LastWorldLocation = NewLocation;
	LastWorldRotation = NewRotation;
	bHasPrevNativeState = true;
}

bool ULyraAnimInstance::ReadBlueprintVector(const FName& PropertyName, FVector& OutValue) const
{
	if (const FStructProperty* StructProp = FindFProperty<FStructProperty>(GetClass(), PropertyName))
	{
		if (StructProp->Struct == TBaseStructure<FVector>::Get())
		{
			OutValue = StructProp->ContainerPtrToValuePtr<FVector>(this) ? *StructProp->ContainerPtrToValuePtr<FVector>(this) : FVector::ZeroVector;
			return true;
		}
	}
	return false;
}

bool ULyraAnimInstance::ReadBlueprintRotator(const FName& PropertyName, FRotator& OutValue) const
{
	if (const FStructProperty* StructProp = FindFProperty<FStructProperty>(GetClass(), PropertyName))
	{
		if (StructProp->Struct == TBaseStructure<FRotator>::Get())
		{
			OutValue = *StructProp->ContainerPtrToValuePtr<FRotator>(this);
			return true;
		}
	}
	return false;
}

bool ULyraAnimInstance::ReadBlueprintBool(const FName& PropertyName, bool& OutValue) const
{
	if (const FBoolProperty* BoolProp = FindFProperty<FBoolProperty>(GetClass(), PropertyName))
	{
		OutValue = BoolProp->GetPropertyValue_InContainer(this);
		return true;
	}
	return false;
}

bool ULyraAnimInstance::ReadBlueprintFloat(const FName& PropertyName, float& OutValue) const
{
	if (const FFloatProperty* FloatProp = FindFProperty<FFloatProperty>(GetClass(), PropertyName))
	{
		OutValue = FloatProp->GetPropertyValue_InContainer(this);
		return true;
	}
	if (const FDoubleProperty* DoubleProp = FindFProperty<FDoubleProperty>(GetClass(), PropertyName))
	{
		OutValue = static_cast<float>(DoubleProp->GetPropertyValue_InContainer(this));
		return true;
	}
	return false;
}

void ULyraAnimInstance::CompareWithBlueprint()
{
	int32 DiffCount = 0;

	auto CompareVector = [this, &DiffCount](const TCHAR* Name, const FVector& NativeValue, float Tolerance)
	{
		FVector BpValue;
		if (!ReadBlueprintVector(FName(Name), BpValue))
		{
			return;
		}
		if (!NativeValue.Equals(BpValue, Tolerance))
		{
			++DiffCount;
			UE_LOG(LogTemp, Log, TEXT("[CompareAnim] %s C++=(%.3f,%.3f,%.3f) BP=(%.3f,%.3f,%.3f)"),
				Name, NativeValue.X, NativeValue.Y, NativeValue.Z, BpValue.X, BpValue.Y, BpValue.Z);
		}
	};

	auto CompareBool = [this, &DiffCount](const TCHAR* Name, bool bNativeValue)
	{
		bool bBpValue = false;
		if (!ReadBlueprintBool(FName(Name), bBpValue))
		{
			return;
		}
		if (bNativeValue != bBpValue)
		{
			++DiffCount;
			UE_LOG(LogTemp, Log, TEXT("[CompareAnim] %s C++=%d BP=%d"), Name, bNativeValue ? 1 : 0, bBpValue ? 1 : 0);
		}
	};

	auto CompareFloat = [this, &DiffCount](const TCHAR* Name, float NativeValue, float Tolerance)
	{
		float BpValue = 0.0f;
		if (!ReadBlueprintFloat(FName(Name), BpValue))
		{
			return;
		}
		if (!FMath::IsNearlyEqual(NativeValue, BpValue, Tolerance))
		{
			++DiffCount;
			UE_LOG(LogTemp, Log, TEXT("[CompareAnim] %s C++=%.3f BP=%.3f"), Name, NativeValue, BpValue);
		}
	};

	if (!bHasPrevNativeState)
	{
		return;
	}

	// BP 的线程安全更新晚于原生更新执行，所以这里读到的是上一帧的 BP 值，
	// 统一用上一帧的原生状态与之比较。
	const FNativeAnimState& Prev = PrevNativeState;

	CompareVector(TEXT("WorldLocation"), Prev.WorldLocation, 0.5f);
	CompareVector(TEXT("WorldVelocity"), Prev.WorldVelocity, 1.0f);
	CompareVector(TEXT("LocalVelocity2D"), Prev.LocalVelocity2D, 1.0f);
	CompareVector(TEXT("LocalAcceleration2D"), Prev.LocalAcceleration2D, 1.0f);
	CompareBool(TEXT("IsOnGround"), Prev.bIsOnGround);
	CompareBool(TEXT("IsCrouching"), Prev.bIsCrouching);
	CompareBool(TEXT("IsFalling"), Prev.bIsFalling);
	CompareBool(TEXT("IsJumping"), Prev.bIsJumping);
	CompareBool(TEXT("HasVelocity"), Prev.bHasVelocity);
	CompareBool(TEXT("HasAcceleration"), Prev.bHasAcceleration);
	CompareFloat(TEXT("DisplacementSpeed"), Prev.DisplacementSpeed, 1.0f);
	CompareFloat(TEXT("YawDeltaSinceLastUpdate"), Prev.YawDeltaSinceLastUpdate, 1.0f);

	CompareDiffCount += DiffCount;
	if ((++CompareFrameCounter % 30) == 0)
	{
		UE_LOG(LogTemp, Log, TEXT("[CompareAnim] frame=%d 本帧差异=%d 累计差异=%d"),
			CompareFrameCounter, DiffCount, CompareDiffCount);
	}
}

bool ULyraAnimInstance::WriteBlueprintVector(const FName& PropertyName, const FVector& Value)
{
	if (FStructProperty* StructProp = FindFProperty<FStructProperty>(GetClass(), PropertyName))
	{
		if (StructProp->Struct == TBaseStructure<FVector>::Get())
		{
			*StructProp->ContainerPtrToValuePtr<FVector>(this) = Value;
			return true;
		}
	}
	return false;
}

bool ULyraAnimInstance::WriteBlueprintFloat(const FName& PropertyName, float Value)
{
	if (FFloatProperty* FloatProp = FindFProperty<FFloatProperty>(GetClass(), PropertyName))
	{
		FloatProp->SetPropertyValue_InContainer(this, Value);
		return true;
	}
	if (FDoubleProperty* DoubleProp = FindFProperty<FDoubleProperty>(GetClass(), PropertyName))
	{
		DoubleProp->SetPropertyValue_InContainer(this, static_cast<double>(Value));
		return true;
	}
	return false;
}

bool ULyraAnimInstance::WriteBlueprintBool(const FName& PropertyName, bool bValue)
{
	if (FBoolProperty* BoolProp = FindFProperty<FBoolProperty>(GetClass(), PropertyName))
	{
		BoolProp->SetPropertyValue_InContainer(this, bValue);
		return true;
	}
	return false;
}

void ULyraAnimInstance::MirrorNativeStateToBlueprint()
{
	// 已接管的 BP 函数：UpdateLocationData、UpdateAimingData、UpdateCharacterStateData
	WriteBlueprintVector(TEXT("WorldLocation"), NativeState.WorldLocation);
	WriteBlueprintFloat(TEXT("DisplacementSinceLastUpdate"), NativeState.DisplacementSinceLastUpdate);
	WriteBlueprintFloat(TEXT("DisplacementSpeed"), NativeState.DisplacementSpeed);
	WriteBlueprintFloat(TEXT("AimPitch"), NativeState.AimPitch);

	// 角色状态：蹲伏/落地/下落/跳跃
	WriteBlueprintBool(TEXT("IsCrouching"), NativeState.bIsCrouching);
	WriteBlueprintBool(TEXT("CrouchStateChange"), NativeState.bIsCrouching != bWasCrouchingLastUpdate);
	WriteBlueprintBool(TEXT("WasCrouchingLastUpdate"), bWasCrouchingLastUpdate);
	WriteBlueprintBool(TEXT("IsOnGround"), NativeState.bIsOnGround);
	WriteBlueprintBool(TEXT("IsFalling"), NativeState.bIsFalling);
	WriteBlueprintBool(TEXT("IsJumping"), NativeState.bIsJumping);
	WriteBlueprintBool(TEXT("ADSStateChanged"), false);
	WriteBlueprintBool(TEXT("WasADSLastUpdate"), false);

	bWasCrouchingLastUpdate = NativeState.bIsCrouching;
}
