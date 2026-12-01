// FARBOUND 主角色实现。

#include "Character/FarboundCharacter.h"

#include "Camera/CameraComponent.h"
#include "Character/LyraCharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"

AFarboundCharacter::AFarboundCharacter(const FObjectInitializer& ObjectInitializer)
	// 用 Lyra 的移动组件替换默认组件，AnimBP 里的 Cast 才能成功。
	: Super(ObjectInitializer.SetDefaultSubobjectClass<ULyraCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(42.0f, 96.0f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 400.0f;
	CameraBoom->bUsePawnControlRotation = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	// 迁移过来的 Manny 网格与 AnimBP
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> MeshAsset(TEXT("/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny.SKM_Manny"));
	if (MeshAsset.Succeeded())
	{
		GetMesh()->SetSkeletalMesh(MeshAsset.Object);
	}

	static ConstructorHelpers::FClassFinder<UAnimInstance> AnimClassFinder(TEXT("/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base"));
	if (AnimClassFinder.Succeeded())
	{
		GetMesh()->SetAnimInstanceClass(AnimClassFinder.Class);
	}

	static ConstructorHelpers::FClassFinder<UAnimInstance> LayerClassFinder(TEXT("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/ABP_UnarmedAnimLayers"));
	if (LayerClassFinder.Succeeded())
	{
		DefaultAnimLayerClass = LayerClassFinder.Class;
	}

	GetMesh()->SetRelativeLocation(FVector(0.0f, 0.0f, -96.0f));
	GetMesh()->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
}

void AFarboundCharacter::BeginPlay()
{
	Super::BeginPlay();

	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	UE_LOG(LogTemp, Log, TEXT("[Farbound] BeginPlay AnimInstance=%s MovementComponent=%s"),
		*GetNameSafe(AnimInstance ? AnimInstance->GetClass() : nullptr),
		*GetNameSafe(GetCharacterMovement()));

	if (AnimInstance && DefaultAnimLayerClass)
	{
		AnimInstance->LinkAnimClassLayers(DefaultAnimLayerClass);
		UAnimInstance* Linked = AnimInstance->GetLinkedAnimLayerInstanceByClass(DefaultAnimLayerClass);
		UE_LOG(LogTemp, Log, TEXT("[Farbound] LinkAnimClassLayers %s -> %s"),
			*GetNameSafe(DefaultAnimLayerClass), *GetNameSafe(Linked));
	}

	if (const ULyraCharacterMovementComponent* LyraMove = Cast<ULyraCharacterMovementComponent>(GetCharacterMovement()))
	{
		UE_LOG(LogTemp, Log, TEXT("[Farbound] LyraMovementComponent OK, GroundInfo 可用"));
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("[Farbound] 移动组件不是 ULyraCharacterMovementComponent"));
	}
}

void AFarboundCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	PlayerInputComponent->BindAxis(TEXT("MoveForward"), this, &AFarboundCharacter::MoveForward);
	PlayerInputComponent->BindAxis(TEXT("MoveRight"), this, &AFarboundCharacter::MoveRight);
	PlayerInputComponent->BindAxis(TEXT("Turn"), this, &AFarboundCharacter::AddControllerYawInput);
	PlayerInputComponent->BindAxis(TEXT("LookUp"), this, &AFarboundCharacter::AddControllerPitchInput);
}

void AFarboundCharacter::MoveForward(float Value)
{
	if (Controller && !FMath::IsNearlyZero(Value))
	{
		const FRotator YawRotation(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
		AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X), Value);
	}
}

void AFarboundCharacter::MoveRight(float Value)
{
	if (Controller && !FMath::IsNearlyZero(Value))
	{
		const FRotator YawRotation(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
		AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y), Value);
	}
}

void AFarboundCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 每 60 帧打一次状态，验证动画层拿到的数据在变化。
	if (++LogFrameCounter % 60 == 0)
	{
		const UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
		ULyraCharacterMovementComponent* LyraMove = Cast<ULyraCharacterMovementComponent>(GetCharacterMovement());

		const float GroundDistance = LyraMove ? LyraMove->GetGroundInfo().GroundDistance : -1.0f;
		const float Speed = GetVelocity().Size2D();

		UE_LOG(LogTemp, Log, TEXT("[Farbound] Anim=%s Speed=%.1f GroundDistance=%.1f IsFalling=%d"),
			*GetNameSafe(AnimInstance ? AnimInstance->GetClass() : nullptr),
			Speed, GroundDistance, GetCharacterMovement()->IsFalling() ? 1 : 0);
	}

	// 阶段 B：分别在静止和移动状态导出一次 AnimBP 变量，用于确定原生状态层要算什么。
	const float CurrentSpeed = GetVelocity().Size2D();
	if (!bDumpedIdle && LogFrameCounter >= 90 && CurrentSpeed < 1.0f)
	{
		DumpAnimProperties(TEXT("IDLE"));
		bDumpedIdle = true;
	}
	if (!bDumpedMoving && CurrentSpeed > 1.0f)
	{
		DumpAnimProperties(TEXT("MOVE"));
		bDumpedMoving = true;
	}
}

void AFarboundCharacter::DumpAnimProperties(const TCHAR* Tag)
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!AnimInstance)
	{
		return;
	}

	UClass* AnimClass = AnimInstance->GetClass();
	UE_LOG(LogTemp, Log, TEXT("[AnimProbe] ==== %s dump begin (%s) ===="), Tag, *GetNameSafe(AnimClass));

	int32 DumpedCount = 0;
	for (TFieldIterator<FProperty> It(AnimClass); It; ++It)
	{
		FProperty* Prop = *It;
		if (Prop->GetOwnerStruct() != AnimClass)
		{
			continue; // 只看 AnimBP 自己声明的变量，跳过 UAnimInstance 原生属性
		}

		FString Value;
		Prop->ExportTextItem_Direct(Value, Prop->ContainerPtrToValuePtr<void>(AnimInstance), nullptr, AnimInstance, PPF_None);
		UE_LOG(LogTemp, Log, TEXT("[AnimProbe] %s = %s"), *Prop->GetName(), *Value);
		++DumpedCount;
	}

	UE_LOG(LogTemp, Log, TEXT("[AnimProbe] ==== %s dump end, %d props ===="), Tag, DumpedCount);
}
