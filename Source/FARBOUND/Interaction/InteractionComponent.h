#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "SmartObjectRuntime.h"
#include "SmartObjectTypes.h"
#include "Weapon/WeaponAnimComponent.h"

#include "InteractionComponent.generated.h"

class AActor;
class UAnimMontage;
class UContextualAnimSceneActorComponent;
class UInteractionBehaviorDefinition;
class USmartObjectComponent;

UENUM(BlueprintType)
enum class EFarboundInteractionState : uint8
{
	Idle,
	Approaching,
	Playing,
	Exiting
};

USTRUCT(BlueprintType)
struct FInteractionCandidate
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	FSmartObjectSlotHandle SlotHandle;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	TWeakObjectPtr<AActor> TargetActor;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	TWeakObjectPtr<USmartObjectComponent> SmartObjectComp;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	FTransform SlotTransform = FTransform::Identity;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	TWeakObjectPtr<const UInteractionBehaviorDefinition> BehaviorDef;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	float Score = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Interaction")
	float Distance = 0.0f;

	bool IsValid() const { return SlotHandle.IsValid() && TargetActor.IsValid(); }
	void Reset()
	{
		SlotHandle = FSmartObjectSlotHandle();
		TargetActor.Reset();
		SmartObjectComp.Reset();
		SlotTransform = FTransform::Identity;
		BehaviorDef.Reset();
		Score = 0.0f;
		Distance = 0.0f;
	}
};

/**
 * 玩家交互组件：负责 SmartObject 检索选优、Slot Claim/Release、自动走近与打断、
 * MotionWarping 对齐微调、ContextualAnimation 双端同步播放以及结束状态恢复。
 */
UCLASS(ClassGroup = (Farbound), meta = (BlueprintSpawnableComponent))
class FARBOUND_API UInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	UInteractionComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 检索当前最佳可交互候选。 */
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	bool FindBestCandidate(FInteractionCandidate& OutCandidate) const;

	/** 玩家按下交互键入口：检索 + Claim + 走近/直进 + 动作播放（占用时再按则取消释放）。 */
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	bool TryInteract();

	/** 主动取消当前交互、恢复控制权并释放占用的 SmartObject Slot。 */
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	void CancelInteraction();

	/** 玩家移动输入通知：走近阶段触发主动打断。 */
	void NotifyPlayerMovementInput(const FVector2D& MoveAxis);

	/** 玩家跳跃输入通知：走近阶段触发主动打断。 */
	void NotifyPlayerJumpInput();

	UFUNCTION(BlueprintPure, Category = "Interaction")
	EFarboundInteractionState GetInteractionState() const { return CurrentState; }

	UFUNCTION(BlueprintPure, Category = "Interaction")
	bool HasActiveClaim() const { return ActiveClaimHandle.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "Interaction")
	const FInteractionCandidate& GetFocusedCandidate() const { return FocusedCandidate; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Search", meta = (ClampMin = "50.0"))
	float SearchRadius = 350.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Search", meta = (ClampMin = "50.0"))
	float SearchHalfHeight = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Search", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float MinViewDot = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Search", meta = (ClampMin = "0.0"))
	float ViewScoreWeight = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Search", meta = (ClampMin = "0.0"))
	float DistanceScoreWeight = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Search", meta = (ClampMin = "0.02"))
	float FocusScanInterval = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Search")
	bool bEnablePassiveFocusScan = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach", meta = (ClampMin = "0.0"))
	float DirectInteractDistance = 80.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach", meta = (ClampMin = "5.0"))
	float ArrivalDistanceThreshold = 25.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach", meta = (ClampMin = "1.0", ClampMax = "90.0"))
	float ArrivalYawThreshold = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach", meta = (ClampMin = "10.0"))
	float WaypointAcceptanceRadius = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach", meta = (ClampMin = "20.0"))
	float SlowdownDistance = 90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float MinApproachInputScale = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach", meta = (ClampMin = "1.0"))
	float FinalTurnInterpSpeed = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach", meta = (ClampMin = "0.5"))
	float ApproachTimeoutSeconds = 4.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach", meta = (ClampMin = "0.2"))
	float StuckTimeoutSeconds = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Approach", meta = (ClampMin = "1.0"))
	float StuckMinMoveDistance = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Playback", meta = (ClampMin = "0.0"))
	float DefaultWarpStartTime = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Playback", meta = (ClampMin = "0.05"))
	float DefaultWarpEndTime = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Playback", meta = (ClampMin = "1.0"))
	float PlayingSafetyTimeoutSeconds = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Playback")
	bool bUnequipWeaponDuringInteract = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|IK")
	bool bEnableInteractHandIK = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|IK", meta = (ClampMin = "1.0"))
	float HandIKAlphaInterpSpeed = 18.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|IK", meta = (ClampMin = "5.0"))
	float HandIKMaxErrorDistance = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|IK")
	FVector RightElbowJointTargetLocalOffset = FVector(-20.0f, 35.0f, -15.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Debug")
	bool bDrawDebug = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Search")
	TEnumAsByte<ECollisionChannel> LineOfSightChannel = ECC_Visibility;

protected:

	void BeginApproach();
	void TickApproach(float DeltaTime);
	void OnApproachArrived();
	void StartInteractionPlayback();
	bool TryStartContextualAnimation();
	bool TryStartFallbackMotionWarpingMontage();
	void FinishInteraction(bool bInterrupted);

	UFUNCTION()
	void HandleContextualAnimLeftScene(UContextualAnimSceneActorComponent* SceneActorComponent);

	UFUNCTION()
	void HandleFallbackMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);

	void StashWeaponIfNeeded();
	void RestoreWeaponIfNeeded();
	void UpdateInteractHandIK(float DeltaTime);
	void ClearInteractHandIK();
	void SaveAndOverrideMovementSettings();
	void RestoreCharacterMovementSettings();
	void ReleaseClaimedSlot();
	void GetViewPoint(FVector& OutLocation, FVector& OutForward) const;
	bool PassesLineOfSightCheck(const FVector& ViewLocation, const AActor* TargetActor, const FTransform& SlotTransform) const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction|State")
	EFarboundInteractionState CurrentState = EFarboundInteractionState::Idle;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction|State")
	FSmartObjectClaimHandle ActiveClaimHandle;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction|State")
	TWeakObjectPtr<AActor> ActiveTargetActor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction|State")
	FTransform ActiveSlotTransform = FTransform::Identity;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction|State")
	TWeakObjectPtr<const UInteractionBehaviorDefinition> ActiveBehaviorDef;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction|State")
	FInteractionCandidate FocusedCandidate;

	TWeakObjectPtr<UAnimMontage> ActiveFallbackMontage;
	TWeakObjectPtr<UContextualAnimSceneActorComponent> BoundPlayerCAComp;

	TArray<FVector> ApproachPathPoints;
	int32 CurrentPathIndex = 0;
	float ApproachElapsedTime = 0.0f;
	float StuckTimer = 0.0f;
	FVector LastProgressLocation = FVector::ZeroVector;
	float PlayingElapsedTime = 0.0f;

	bool bHasSavedMovementFlags = false;
	bool bSavedUseControllerRotationYaw = true;
	bool bSavedOrientRotationToMovement = false;

	bool bHasSavedWeapon = false;
	EWeaponAnimType SavedWeaponType = EWeaponAnimType::Unarmed;

	float CurrentHandIKAlpha = 0.0f;
	float FocusScanAccumulator = 0.0f;
};
