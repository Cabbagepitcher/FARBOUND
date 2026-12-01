// 武器动画层组件实现。

#include "Weapon/WeaponAnimComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/Character.h"

UWeaponAnimComponent::UWeaponAnimComponent()
{
	PrimaryComponentTick.bCanEverTick = true;

	auto MakeEntry = [](FName Name, const TCHAR* LayerPath, const TCHAR* EquipPath, const TCHAR* UnequipPath)
	{
		FWeaponAnimEntry Entry;
		Entry.DisplayName = Name;
		Entry.LayerClass = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(LayerPath));
		if (EquipPath)
		{
			Entry.EquipMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(EquipPath));
		}
		if (UnequipPath)
		{
			Entry.UnequipMontage = TSoftObjectPtr<UAnimMontage>(FSoftObjectPath(UnequipPath));
		}
		return Entry;
	};

	WeaponEntries.Add(MakeEntry(TEXT("Unarmed"),
		TEXT("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/ABP_UnarmedAnimLayers.ABP_UnarmedAnimLayers_C"),
		nullptr,
		TEXT("/Game/Characters/Heroes/Mannequin/Animations/Actions/AM_MM_Generic_Unequip.AM_MM_Generic_Unequip")));

	WeaponEntries.Add(MakeEntry(TEXT("Rifle"),
		TEXT("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/ABP_RifleAnimLayers.ABP_RifleAnimLayers_C"),
		TEXT("/Game/Weapons/Rifle/Animations/AM_MM_Rifle_Equip.AM_MM_Rifle_Equip"),
		TEXT("/Game/Characters/Heroes/Mannequin/Animations/Actions/AM_MM_Generic_Unequip.AM_MM_Generic_Unequip")));

	WeaponEntries.Add(MakeEntry(TEXT("Pistol"),
		TEXT("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Pistol/ABP_PistolAnimLayers.ABP_PistolAnimLayers_C"),
		TEXT("/Game/Weapons/Pistol/Animations/AM_MM_Pistol_Equip.AM_MM_Pistol_Equip"),
		TEXT("/Game/Characters/Heroes/Mannequin/Animations/Actions/AM_MM_Generic_Unequip.AM_MM_Generic_Unequip")));

	WeaponEntries.Add(MakeEntry(TEXT("Shotgun"),
		TEXT("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Shotgun/ABP_ShotgunAnimLayers.ABP_ShotgunAnimLayers_C"),
		nullptr,
		TEXT("/Game/Characters/Heroes/Mannequin/Animations/Actions/AM_MM_Generic_Unequip.AM_MM_Generic_Unequip")));
}

void UWeaponAnimComponent::BeginPlay()
{
	Super::BeginPlay();

	// AnimInstance 可能晚于组件初始化创建，这里先尝试一次，失败则在 Tick 里重试。
	if (GetMainAnimInstance())
	{
		ApplyWeaponLayer(EWeaponAnimType::Unarmed);
		bPendingInitialEquip = false;
	}
}

void UWeaponAnimComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bPendingInitialEquip && GetMainAnimInstance())
	{
		ApplyWeaponLayer(EWeaponAnimType::Unarmed);
		bPendingInitialEquip = false;
	}
}

UAnimInstance* UWeaponAnimComponent::GetMainAnimInstance() const
{
	const ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerCharacter || !OwnerCharacter->GetMesh())
	{
		return nullptr;
	}
	return OwnerCharacter->GetMesh()->GetAnimInstance();
}

const FWeaponAnimEntry* UWeaponAnimComponent::FindEntry(EWeaponAnimType Type) const
{
	const int32 Index = static_cast<int32>(Type);
	return WeaponEntries.IsValidIndex(Index) ? &WeaponEntries[Index] : nullptr;
}

void UWeaponAnimComponent::EquipWeapon(EWeaponAnimType NewWeapon)
{
	if (NewWeapon == CurrentWeapon)
	{
		return;
	}
	ApplyWeaponLayer(NewWeapon);
}

void UWeaponAnimComponent::NextWeapon()
{
	const int32 Count = WeaponEntries.Num();
	if (Count <= 1)
	{
		return;
	}
	const int32 Next = (static_cast<int32>(CurrentWeapon) + 1) % Count;
	EquipWeapon(static_cast<EWeaponAnimType>(Next));
}

void UWeaponAnimComponent::PreviousWeapon()
{
	const int32 Count = WeaponEntries.Num();
	if (Count <= 1)
	{
		return;
	}
	const int32 Prev = (static_cast<int32>(CurrentWeapon) - 1 + Count) % Count;
	EquipWeapon(static_cast<EWeaponAnimType>(Prev));
}

void UWeaponAnimComponent::PlayMontage(UAnimInstance* AnimInstance, UAnimMontage* Montage)
{
	if (AnimInstance && Montage)
	{
		AnimInstance->Montage_Play(Montage);
	}
}

void UWeaponAnimComponent::ApplyWeaponLayer(EWeaponAnimType NewWeapon)
{
	UAnimInstance* AnimInstance = GetMainAnimInstance();
	if (!AnimInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("[WeaponAnim] AnimInstance 尚未就绪，跳过切换"));
		return;
	}

	// 1. 旧层播放卸下蒙太奇
	if (const FWeaponAnimEntry* OldEntry = FindEntry(CurrentWeapon))
	{
		PlayMontage(AnimInstance, OldEntry->UnequipMontage.LoadSynchronous());
	}

	// 2. 解开旧层
	if (const FWeaponAnimEntry* OldEntry = FindEntry(CurrentWeapon))
	{
		if (UClass* OldClass = OldEntry->LayerClass.LoadSynchronous())
		{
			AnimInstance->UnlinkAnimClassLayers(OldClass);
			UE_LOG(LogTemp, Log, TEXT("[WeaponAnim] UnlinkAnimClassLayers %s"), *GetNameSafe(OldClass));
		}
	}

	// 3. 链接新层
	const FWeaponAnimEntry* NewEntry = FindEntry(NewWeapon);
	if (!NewEntry)
	{
		return;
	}

	UClass* NewClass = NewEntry->LayerClass.LoadSynchronous();
	if (!NewClass)
	{
		UE_LOG(LogTemp, Error, TEXT("[WeaponAnim] 找不到层类：%s"), *NewEntry->LayerClass.ToString());
		return;
	}

	AnimInstance->LinkAnimClassLayers(NewClass);
	UAnimInstance* LinkedInstance = AnimInstance->GetLinkedAnimLayerInstanceByClass(NewClass);
	UE_LOG(LogTemp, Log, TEXT("[WeaponAnim] LinkAnimClassLayers %s -> %s"),
		*GetNameSafe(NewClass), *GetNameSafe(LinkedInstance));

	// 4. 新层播放装备蒙太奇
	PlayMontage(AnimInstance, NewEntry->EquipMontage.LoadSynchronous());

	UE_LOG(LogTemp, Log, TEXT("[WeaponAnim] Equipped %s layer=%s"), *NewEntry->DisplayName.ToString(), *GetNameSafe(NewClass));

	CurrentWeapon = NewWeapon;
}
