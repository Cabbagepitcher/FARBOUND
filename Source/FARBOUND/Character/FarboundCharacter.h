// FARBOUND 主角色：使用 Lyra 的移动组件与迁移过来的 AnimBP。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"

#include "FarboundCharacter.generated.h"

class UCameraComponent;
class USpringArmComponent;
class UWeaponAnimComponent;
class UFootstepAudioComponent;

UCLASS()
class FARBOUND_API AFarboundCharacter : public ACharacter
{
	GENERATED_BODY()

public:

	AFarboundCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

protected:

	void MoveForward(float Value);
	void MoveRight(float Value);

	void OnWeapon1();
	void OnWeapon2();
	void OnWeapon3();
	void OnWeapon4();

	void OnJumpPressed();
	void OnJumpReleased();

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

private:

	// 诊断日志计数，用于确认 AnimBP 与移动状态在运行时真的在更新。
	int32 LogFrameCounter = 0;
	bool bDumpedIdle = false;
	bool bDumpedMoving = false;
	bool bSurfaceTestSpawned = false;
};
