// FARBOUND 主角色：使用 Lyra 的移动组件与迁移过来的 AnimBP。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"

#include "FarboundCharacter.generated.h"

class UCameraComponent;
class USpringArmComponent;
class UWeaponAnimComponent;
class UFootstepAudioComponent;
class UInteractionComponent;
class UMotionWarpingComponent;
class UContextualAnimSceneActorComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

UCLASS()
class FARBOUND_API AFarboundCharacter : public ACharacter
{
	GENERATED_BODY()

public:

	AFarboundCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;

protected:

	void HandleMove(const FInputActionValue& Value);
	void HandleLook(const FInputActionValue& Value);

	void MoveForward(float Value);
	void MoveRight(float Value);

	void OnWeapon1();
	void OnWeapon2();
	void OnWeapon3();
	void OnWeapon4();

	void OnJumpPressed();
	void OnJumpReleased();

	void OnInteractPressed();

	// 阶段 B 对拍用：把 AnimBP 自己声明的变量按帧导出来。
	void DumpAnimProperties(const TCHAR* Tag);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> FollowCamera;

	// 武器动画层：负责切换 Unarmed/Rifle/Pistol/Shotgun 层与装备蒙太奇。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	TObjectPtr<UWeaponAnimComponent> WeaponAnimComponent;

	// 脚步音效：由 C++ 脚步 Notify 驱动。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Footstep")
	TObjectPtr<UFootstepAudioComponent> FootstepAudioComponent;

	// 交互、动作扭曲与动画上下文组件。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	TObjectPtr<UInteractionComponent> InteractionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	TObjectPtr<UMotionWarpingComponent> MotionWarpingComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	TObjectPtr<UContextualAnimSceneActorComponent> ContextualAnimComponent;

	// ===== Enhanced Input（具体 IA / IMC 资产在蓝图里赋初值） =====
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> Weapon1Action;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> Weapon2Action;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> Weapon3Action;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> Weapon4Action;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> InteractAction;

private:

	// 诊断日志计数，用于确认 AnimBP 与移动状态在运行时真的在更新。
	int32 LogFrameCounter = 0;
	bool bDumpedIdle = false;
	bool bDumpedMoving = false;
	bool bSurfaceTestSpawned = false;
};
