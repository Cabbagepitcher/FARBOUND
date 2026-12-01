// 武器动画层组件：负责 LinkAnimClassLayers 切换武器层，并播放装备/卸下蒙太奇。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "WeaponAnimComponent.generated.h"

class UAnimInstance;
class UAnimMontage;

UENUM(BlueprintType)
enum class EWeaponAnimType : uint8
{
	Unarmed,
	Rifle,
	Pistol,
	Shotgun
};

USTRUCT(BlueprintType)
struct FWeaponAnimEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	FName DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	TSoftClassPtr<UAnimInstance> LayerClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	TSoftObjectPtr<UAnimMontage> EquipMontage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	TSoftObjectPtr<UAnimMontage> UnequipMontage;
};

UCLASS(ClassGroup = (Farbound), meta = (BlueprintSpawnableComponent))
class FARBOUND_API UWeaponAnimComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UWeaponAnimComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void EquipWeapon(EWeaponAnimType NewWeapon);

	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void NextWeapon();

	UFUNCTION(BlueprintCallable, Category = "Weapon")
	void PreviousWeapon();

	UFUNCTION(BlueprintPure, Category = "Weapon")
	EWeaponAnimType GetCurrentWeapon() const { return CurrentWeapon; }

protected:

	UAnimInstance* GetMainAnimInstance() const;
	const FWeaponAnimEntry* FindEntry(EWeaponAnimType Type) const;

	void ApplyWeaponLayer(EWeaponAnimType NewWeapon);
	static void PlayMontage(UAnimInstance* AnimInstance, UAnimMontage* Montage);

	UPROPERTY(EditAnywhere, Category = "Weapon")
	TArray<FWeaponAnimEntry> WeaponEntries;

	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	EWeaponAnimType CurrentWeapon = EWeaponAnimType::Unarmed;

	bool bPendingInitialEquip = true;
};
