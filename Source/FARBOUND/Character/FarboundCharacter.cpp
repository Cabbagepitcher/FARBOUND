// FARBOUND 主角色实现。

#include "Character/FarboundCharacter.h"

#include "Camera/CameraComponent.h"
#include "Character/LyraCharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "ContextualAnimSceneActorComponent.h"
#include "Debug/SurfaceTestActor.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Footstep/FootstepAudioComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Interaction/InteractionComponent.h"
#include "MotionWarpingComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UnrealType.h"
#include "Weapon/WeaponAnimComponent.h"

static TAutoConsoleVariable<int32> CVarSpawnSurfaceTest(
	TEXT("Farbound.SpawnSurfaceTest"),
	0,
	TEXT("1 = 在角色前方生成三块不同物理材质的测试地板，用于验证脚步表面差异。"),
	ECVF_Default);

AFarboundCharacter::AFarboundCharacter(const FObjectInitializer& ObjectInitializer)
	// 用 Lyra 的移动组件替换默认组件，AnimBP 里的 Cast 才能成功。
	: Super(ObjectInitializer.SetDefaultSubobjectClass<ULyraCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(42.0f, 96.0f);

	// 与 Lyra 原版一致：朝向跟随控制器 Yaw，不跟随移动方向。
	// Pitch 必须为 false —— ControlRotation.Pitch 是 0~360 回绕值，直接作用到身体会导致角色向上翻；
	// 俯仰由动画层的 AimPitch 负责。
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 720.0f, 0.0f);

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

	WeaponAnimComponent = CreateDefaultSubobject<UWeaponAnimComponent>(TEXT("WeaponAnimComponent"));
	FootstepAudioComponent = CreateDefaultSubobject<UFootstepAudioComponent>(TEXT("FootstepAudioComponent"));
	InteractionComponent = CreateDefaultSubobject<UInteractionComponent>(TEXT("InteractionComponent"));
	MotionWarpingComponent = CreateDefaultSubobject<UMotionWarpingComponent>(TEXT("MotionWarpingComponent"));
	ContextualAnimComponent = CreateDefaultSubobject<UContextualAnimSceneActorComponent>(TEXT("ContextualAnimComponent"));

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

	if (AnimInstance)
	{
		UE_LOG(LogTemp, Log, TEXT("[Farbound] 动画层由 WeaponAnimComponent 负责链接"));
	}

	if (CVarSpawnSurfaceTest.GetValueOnGameThread() > 0 && !bSurfaceTestSpawned && GetWorld())
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector SpawnLocation = GetActorLocation() + GetActorForwardVector() * 200.0f + FVector(0.0f, 0.0f, -96.0f);
		if (ASurfaceTestActor* TestActor = GetWorld()->SpawnActor<ASurfaceTestActor>(ASurfaceTestActor::StaticClass(), SpawnLocation, GetActorRotation(), SpawnParams))
		{
			bSurfaceTestSpawned = true;
			UE_LOG(LogTemp, Log, TEXT("[Farbound] 已生成表面测试地板：%s"), *TestActor->GetName());
		}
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

void AFarboundCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();

	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->ClearAllMappings();
			if (DefaultMappingContext)
			{
				Subsystem->AddMappingContext(DefaultMappingContext, 0);
			}
		}
	}
}

void AFarboundCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInput = CastChecked<UEnhancedInputComponent>(PlayerInputComponent);

	if (MoveAction)
	{
		EnhancedInput->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AFarboundCharacter::HandleMove);
	}
	if (LookAction)
	{
		EnhancedInput->BindAction(LookAction, ETriggerEvent::Triggered, this, &AFarboundCharacter::HandleLook);
	}
	if (JumpAction)
	{
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &AFarboundCharacter::OnJumpPressed);
		EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &AFarboundCharacter::OnJumpReleased);
	}
	if (Weapon1Action)
	{
		EnhancedInput->BindAction(Weapon1Action, ETriggerEvent::Started, this, &AFarboundCharacter::OnWeapon1);
	}
	if (Weapon2Action)
	{
		EnhancedInput->BindAction(Weapon2Action, ETriggerEvent::Started, this, &AFarboundCharacter::OnWeapon2);
	}
	if (Weapon3Action)
	{
		EnhancedInput->BindAction(Weapon3Action, ETriggerEvent::Started, this, &AFarboundCharacter::OnWeapon3);
	}
	if (Weapon4Action)
	{
		EnhancedInput->BindAction(Weapon4Action, ETriggerEvent::Started, this, &AFarboundCharacter::OnWeapon4);
	}
	if (InteractAction)
	{
		EnhancedInput->BindAction(InteractAction, ETriggerEvent::Started, this, &AFarboundCharacter::OnInteractPressed);
	}
}

void AFarboundCharacter::HandleMove(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (InteractionComponent)
	{
		InteractionComponent->NotifyPlayerMovementInput(Axis);
		if (InteractionComponent->GetInteractionState() == EFarboundInteractionState::Playing)
		{
			return;
		}
	}
	MoveForward(Axis.Y);
	MoveRight(Axis.X);
}

void AFarboundCharacter::HandleLook(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(Axis.Y);
}

void AFarboundCharacter::OnJumpPressed()
{
	if (InteractionComponent)
	{
		InteractionComponent->NotifyPlayerJumpInput();
		if (InteractionComponent->GetInteractionState() == EFarboundInteractionState::Playing)
		{
			return;
		}
	}
	Jump();
}

void AFarboundCharacter::OnJumpReleased()
{
	StopJumping();
}

void AFarboundCharacter::OnWeapon1()
{
	WeaponAnimComponent->EquipWeapon(EWeaponAnimType::Rifle);
}

void AFarboundCharacter::OnWeapon2()
{
	WeaponAnimComponent->EquipWeapon(EWeaponAnimType::Pistol);
}

void AFarboundCharacter::OnWeapon3()
{
	WeaponAnimComponent->EquipWeapon(EWeaponAnimType::Shotgun);
}

void AFarboundCharacter::OnWeapon4()
{
	WeaponAnimComponent->EquipWeapon(EWeaponAnimType::Unarmed);
}

void AFarboundCharacter::OnInteractPressed()
{
	if (InteractionComponent)
	{
		InteractionComponent->TryInteract();
	}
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

	// CVar 可能在 BeginPlay 之后才由 -ExecCmds 设置，这里持续检查直到生成一次。
	if (!bSurfaceTestSpawned && CVarSpawnSurfaceTest.GetValueOnGameThread() > 0 && GetWorld())
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector SpawnLocation = GetActorLocation() + GetActorForwardVector() * 200.0f + FVector(0.0f, 0.0f, -96.0f);
		if (ASurfaceTestActor* TestActor = GetWorld()->SpawnActor<ASurfaceTestActor>(ASurfaceTestActor::StaticClass(), SpawnLocation, GetActorRotation(), SpawnParams))
		{
			bSurfaceTestSpawned = true;
			UE_LOG(LogTemp, Log, TEXT("[Farbound] 已生成表面测试地板：%s"), *TestActor->GetName());
		}
	}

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
