#include "Interaction/InteractionComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/LyraAnimInstance.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "ContextualAnimSceneActorComponent.h"
#include "ContextualAnimSceneAsset.h"
#include "ContextualAnimTypes.h"
#include "ContextualAnimUtilities.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Interaction/InteractableSmartObjectActor.h"
#include "Interaction/InteractionBehaviorDefinition.h"
#include "MotionWarpingComponent.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "RootMotionModifier_SkewWarp.h"
#include "SmartObjectComponent.h"
#include "SmartObjectRequestTypes.h"
#include "SmartObjectSubsystem.h"
#include "StructUtils/StructView.h"

UInteractionComponent::UInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (CurrentState == EFarboundInteractionState::Idle && bEnablePassiveFocusScan)
	{
		FocusScanAccumulator += DeltaTime;
		if (FocusScanAccumulator >= FocusScanInterval)
		{
			FocusScanAccumulator = 0.0f;
			FInteractionCandidate NewCandidate;
			if (FindBestCandidate(NewCandidate))
			{
				FocusedCandidate = NewCandidate;
			}
			else
			{
				FocusedCandidate.Reset();
			}
		}

		if (bDrawDebug && FocusedCandidate.IsValid() && GetWorld())
		{
			const FVector SlotLoc = FocusedCandidate.SlotTransform.GetLocation();
			const FVector SlotForward = FocusedCandidate.SlotTransform.GetRotation().GetForwardVector();
			DrawDebugSphere(GetWorld(), SlotLoc, 14.0f, 12, FColor::Cyan, false, 0.0f, 0, 1.5f);
			DrawDebugDirectionalArrow(GetWorld(), SlotLoc, SlotLoc + SlotForward * 60.0f, 18.0f, FColor::Cyan, false, 0.0f, 0, 2.0f);
		}
		return;
	}

	if (CurrentState == EFarboundInteractionState::Approaching)
	{
		TickApproach(DeltaTime);
		return;
	}

	if (CurrentState == EFarboundInteractionState::Playing)
	{
		PlayingElapsedTime += DeltaTime;
		UpdateInteractHandIK(DeltaTime);
		if (bDrawDebug && GetWorld())
		{
			const FVector SlotLoc = ActiveSlotTransform.GetLocation();
			const FVector SlotForward = ActiveSlotTransform.GetRotation().GetForwardVector();
			DrawDebugSphere(GetWorld(), SlotLoc, 16.0f, 12, FColor::Green, false, 0.0f, 0, 1.8f);
			DrawDebugDirectionalArrow(GetWorld(), SlotLoc, SlotLoc + SlotForward * 70.0f, 20.0f, FColor::Green, false, 0.0f, 0, 2.5f);
		}

		if (PlayingElapsedTime > PlayingSafetyTimeoutSeconds)
		{
			UE_LOG(LogTemp, Warning, TEXT("[Interaction] 交互动画播放超过 %.1fs 安全阈值，强制结束并恢复控制。"),
				PlayingSafetyTimeoutSeconds);
			FinishInteraction(true);
		}
	}
}

void UInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearInteractHandIK();
	FinishInteraction(true);
	Super::EndPlay(EndPlayReason);
}

void UInteractionComponent::GetViewPoint(FVector& OutLocation, FVector& OutForward) const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		OutLocation = FVector::ZeroVector;
		OutForward = FVector::ForwardVector;
		return;
	}

	if (const APawn* Pawn = Cast<APawn>(Owner))
	{
		if (const APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
		{
			if (PC->PlayerCameraManager)
			{
				OutLocation = PC->PlayerCameraManager->GetCameraLocation();
				OutForward = PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal();
				return;
			}
		}
	}

	FRotator ViewRot;
	Owner->GetActorEyesViewPoint(OutLocation, ViewRot);
	OutForward = ViewRot.Vector().GetSafeNormal();
}

bool UInteractionComponent::PassesLineOfSightCheck(const FVector& ViewLocation, const AActor* TargetActor, const FTransform& SlotTransform) const
{
	const UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();
	if (!World || !Owner || !TargetActor)
	{
		return false;
	}

	FVector TargetPoint = TargetActor->GetActorLocation();
	FVector BoundsOrigin;
	FVector BoundsExtent;
	TargetActor->GetActorBounds(true, BoundsOrigin, BoundsExtent);
	if (!BoundsExtent.IsNearlyZero())
	{
		TargetPoint = BoundsOrigin;
	}
	else
	{
		TargetPoint = SlotTransform.GetLocation() + FVector(0.0f, 0.0f, 80.0f);
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(FarboundInteractionLOS), false, Owner);
	Params.AddIgnoredActor(TargetActor);

	FHitResult Hit;
	const bool bBlocked = World->LineTraceSingleByChannel(Hit, ViewLocation, TargetPoint, LineOfSightChannel, Params);
	return !bBlocked;
}

bool UInteractionComponent::FindBestCandidate(FInteractionCandidate& OutCandidate) const
{
	OutCandidate.Reset();

	const AActor* Owner = GetOwner();
	const UWorld* World = GetWorld();
	USmartObjectSubsystem* SmartObjectSubsystem = USmartObjectSubsystem::GetCurrent(World);
	if (!Owner || !World || !SmartObjectSubsystem)
	{
		return false;
	}

	const FVector OwnerLoc = Owner->GetActorLocation();
	const FBox QueryBox = FBox::BuildAABB(OwnerLoc, FVector(SearchRadius, SearchRadius, SearchHalfHeight));

	FSmartObjectRequestFilter Filter;
	Filter.BehaviorDefinitionClasses.Add(UInteractionBehaviorDefinition::StaticClass());

	const FSmartObjectRequest Request(QueryBox, Filter);
	TArray<FSmartObjectRequestResult> Results;
	if (!SmartObjectSubsystem->FindSmartObjects(Request, Results, Owner))
	{
		return false;
	}

	FVector ViewLoc = FVector::ZeroVector;
	FVector ViewForward = FVector::ForwardVector;
	GetViewPoint(ViewLoc, ViewForward);

	const float Denom = FMath::Max(0.001f, 1.0f - MinViewDot);
	float BestScore = -FLT_MAX;
	bool bFoundAny = false;

	for (const FSmartObjectRequestResult& Result : Results)
	{
		if (!Result.IsValid())
		{
			continue;
		}

		FTransform SlotTransform;
		if (!SmartObjectSubsystem->GetSlotTransformFromRequestResult(Result, SlotTransform))
		{
			continue;
		}

		USmartObjectComponent* SOComp = SmartObjectSubsystem->GetSmartObjectComponentByRequestResult(Result);
		AActor* TargetActor = SOComp ? SOComp->GetOwner() : nullptr;
		if (!TargetActor || TargetActor == Owner)
		{
			continue;
		}

		const UInteractionBehaviorDefinition* BehaviorDef =
			SmartObjectSubsystem->GetBehaviorDefinition<UInteractionBehaviorDefinition>(Result);
		if (!BehaviorDef)
		{
			continue;
		}

		const float Distance = FVector::Dist(OwnerLoc, SlotTransform.GetLocation());
		if (Distance > SearchRadius)
		{
			continue;
		}

		const FVector AimTarget = TargetActor->GetActorLocation() + FVector(0.0f, 0.0f, 80.0f);
		const FVector DirFromView = (AimTarget - ViewLoc).GetSafeNormal();
		const float ViewDot = FVector::DotProduct(ViewForward, DirFromView);
		if (ViewDot < MinViewDot)
		{
			continue;
		}

		if (!PassesLineOfSightCheck(ViewLoc, TargetActor, SlotTransform))
		{
			continue;
		}

		const float ViewNorm = FMath::Clamp((ViewDot - MinViewDot) / Denom, 0.0f, 1.0f);
		const float DistNorm = FMath::Clamp(1.0f - (Distance / SearchRadius), 0.0f, 1.0f);
		const float TotalScore = ViewScoreWeight * ViewNorm + DistanceScoreWeight * DistNorm;

		if (TotalScore > BestScore)
		{
			BestScore = TotalScore;
			OutCandidate.SlotHandle = Result.SlotHandle;
			OutCandidate.TargetActor = TargetActor;
			OutCandidate.SmartObjectComp = SOComp;
			OutCandidate.SlotTransform = SlotTransform;
			OutCandidate.BehaviorDef = BehaviorDef;
			OutCandidate.Score = TotalScore;
			OutCandidate.Distance = Distance;
			bFoundAny = true;
		}
	}

	return bFoundAny;
}

bool UInteractionComponent::TryInteract()
{
	if (ActiveClaimHandle.IsValid())
	{
		if (CurrentState == EFarboundInteractionState::Approaching)
		{
			UE_LOG(LogTemp, Log, TEXT("[Interaction] 走近中再次按交互键，触发取消释放。"));
			CancelInteraction();
		}
		return false;
	}

	AActor* Owner = GetOwner();
	USmartObjectSubsystem* SmartObjectSubsystem = USmartObjectSubsystem::GetCurrent(GetWorld());
	if (!Owner || !SmartObjectSubsystem)
	{
		return false;
	}

	FInteractionCandidate Best;
	if (!FindBestCandidate(Best))
	{
		UE_LOG(LogTemp, Log, TEXT("[Interaction] 未找到符合条件的可交互 SmartObject（Radius=%.1f, MinViewDot=%.2f）。"),
			SearchRadius, MinViewDot);
		if (bDrawDebug && GEngine)
		{
			GEngine->AddOnScreenDebugMessage(4001, 2.0f, FColor::Yellow, TEXT("[Interaction] 未找到可交互对象"));
		}
		return false;
	}

	const FSmartObjectClaimHandle ClaimHandle = SmartObjectSubsystem->MarkSlotAsClaimed(
		Best.SlotHandle,
		ESmartObjectClaimPriority::Normal,
		FConstStructView::Make(FSmartObjectActorUserData(Owner)));

	if (!ClaimHandle.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[Interaction] 目标 %s 的 Slot Claim 失败（可能已被占用或禁用）。"),
			*GetNameSafe(Best.TargetActor.Get()));
		return false;
	}

	ActiveClaimHandle = ClaimHandle;
	ActiveTargetActor = Best.TargetActor;
	ActiveSlotTransform = Best.SlotTransform;
	ActiveBehaviorDef = Best.BehaviorDef;
	FocusedCandidate = Best;

	const FVector SlotLoc = ActiveSlotTransform.GetLocation();
	const FRotator SlotRot = ActiveSlotTransform.Rotator();
	const float HorizontalDist = FVector::Dist2D(Owner->GetActorLocation(), SlotLoc);

	UE_LOG(LogTemp, Log,
		TEXT("[Interaction] Claim 成功！Target=%s Dist2D=%.1fcm Score=%.3f SlotLoc=(%.1f, %.1f, %.1f) SlotYaw=%.1f"),
		*GetNameSafe(ActiveTargetActor.Get()),
		HorizontalDist,
		Best.Score,
		SlotLoc.X, SlotLoc.Y, SlotLoc.Z,
		SlotRot.Yaw);

	if (HorizontalDist <= DirectInteractDistance)
	{
		UE_LOG(LogTemp, Log, TEXT("[Interaction] 距离 <= %.0fcm，跳过走近直接进入动画扭曲对齐。"), DirectInteractDistance);
		SaveAndOverrideMovementSettings();
		OnApproachArrived();
	}
	else
	{
		BeginApproach();
	}
	return true;
}

void UInteractionComponent::SaveAndOverrideMovementSettings()
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character)
	{
		return;
	}

	UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement();
	if (!bHasSavedMovementFlags)
	{
		bSavedUseControllerRotationYaw = Character->bUseControllerRotationYaw;
		bSavedOrientRotationToMovement = MoveComp ? MoveComp->bOrientRotationToMovement : false;
		bHasSavedMovementFlags = true;
	}

	Character->bUseControllerRotationYaw = false;
	if (MoveComp)
	{
		MoveComp->bOrientRotationToMovement = true;
	}
}

void UInteractionComponent::RestoreCharacterMovementSettings()
{
	if (!bHasSavedMovementFlags)
	{
		return;
	}

	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		Character->bUseControllerRotationYaw = bSavedUseControllerRotationYaw;
		if (UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
		{
			MoveComp->bOrientRotationToMovement = bSavedOrientRotationToMovement;
		}
	}

	bHasSavedMovementFlags = false;
}

void UInteractionComponent::StashWeaponIfNeeded()
{
	if (!bUnequipWeaponDuringInteract || bHasSavedWeapon)
	{
		return;
	}

	AActor* Owner = GetOwner();
	UWeaponAnimComponent* WeaponComp = Owner ? Owner->FindComponentByClass<UWeaponAnimComponent>() : nullptr;
	if (!WeaponComp)
	{
		return;
	}

	const EWeaponAnimType Current = WeaponComp->GetCurrentWeapon();
	if (Current != EWeaponAnimType::Unarmed)
	{
		SavedWeaponType = Current;
		bHasSavedWeapon = true;
		WeaponComp->EquipWeapon(EWeaponAnimType::Unarmed);
	}
}

void UInteractionComponent::RestoreWeaponIfNeeded()
{
	if (!bHasSavedWeapon)
	{
		return;
	}

	AActor* Owner = GetOwner();
	if (UWeaponAnimComponent* WeaponComp = Owner ? Owner->FindComponentByClass<UWeaponAnimComponent>() : nullptr)
	{
		WeaponComp->EquipWeapon(SavedWeaponType);
	}

	bHasSavedWeapon = false;
	SavedWeaponType = EWeaponAnimType::Unarmed;
}

void UInteractionComponent::BeginApproach()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		CancelInteraction();
		return;
	}

	const FVector OwnerLoc = Owner->GetActorLocation();
	const FVector SlotLoc = ActiveSlotTransform.GetLocation();

	ApproachPathPoints.Reset();
	if (UNavigationPath* NavPath = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), OwnerLoc, SlotLoc, Owner))
	{
		if (NavPath->IsValid() && NavPath->PathPoints.Num() >= 2)
		{
			ApproachPathPoints = NavPath->PathPoints;
			CurrentPathIndex = 1;
		}
	}

	if (ApproachPathPoints.Num() == 0)
	{
		ApproachPathPoints.Add(SlotLoc);
		CurrentPathIndex = 0;
		UE_LOG(LogTemp, Log, TEXT("[Interaction] NavMesh 路径不可用，退化为直线走近 Slot。"));
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[Interaction] NavMesh 寻路成功，路径点数=%d。"), ApproachPathPoints.Num());
	}

	SaveAndOverrideMovementSettings();
	ApproachElapsedTime = 0.0f;
	StuckTimer = 0.0f;
	PlayingElapsedTime = 0.0f;
	LastProgressLocation = OwnerLoc;
	CurrentState = EFarboundInteractionState::Approaching;

	if (bDrawDebug && GEngine)
	{
		const FString Prompt = ActiveBehaviorDef.IsValid() ? ActiveBehaviorDef->PromptText.ToString() : TEXT("Interact");
		const FString Msg = FString::Printf(TEXT("[Interaction] 正在前往: %s (%s)"),
			*GetNameSafe(ActiveTargetActor.Get()), *Prompt);
		GEngine->AddOnScreenDebugMessage(4001, 2.5f, FColor::Cyan, Msg);
	}
}

void UInteractionComponent::TickApproach(float DeltaTime)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !ActiveTargetActor.IsValid() || !ActiveClaimHandle.IsValid())
	{
		CancelInteraction();
		return;
	}

	ApproachElapsedTime += DeltaTime;
	if (ApproachElapsedTime > ApproachTimeoutSeconds)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Interaction] 自动走近超时（%.1fs），已取消。"), ApproachElapsedTime);
		CancelInteraction();
		return;
	}

	const FVector OwnerLoc = Character->GetActorLocation();
	const FVector SlotLoc = ActiveSlotTransform.GetLocation();
	const float DistToSlot2D = FVector::Dist2D(OwnerLoc, SlotLoc);
	const float TargetYaw = ActiveSlotTransform.Rotator().Yaw;

	if (bDrawDebug && GetWorld())
	{
		FVector PrevPt = OwnerLoc;
		for (int32 Idx = CurrentPathIndex; Idx < ApproachPathPoints.Num(); ++Idx)
		{
			DrawDebugLine(GetWorld(), PrevPt, ApproachPathPoints[Idx], FColor::Yellow, false, 0.0f, 0, 2.0f);
			DrawDebugSphere(GetWorld(), ApproachPathPoints[Idx], 8.0f, 8, FColor::Yellow, false, 0.0f, 0, 1.5f);
			PrevPt = ApproachPathPoints[Idx];
		}
		const FVector Forward = ActiveSlotTransform.GetRotation().GetForwardVector();
		DrawDebugDirectionalArrow(GetWorld(), SlotLoc, SlotLoc + Forward * 75.0f, 22.0f, FColor::Yellow, false, 0.0f, 0, 2.5f);
	}

	UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement();

	if (DistToSlot2D > ArrivalDistanceThreshold)
	{
		if (MoveComp)
		{
			MoveComp->bOrientRotationToMovement = true;
		}

		while (CurrentPathIndex < ApproachPathPoints.Num() - 1)
		{
			const float DistToWaypoint = FVector::Dist2D(OwnerLoc, ApproachPathPoints[CurrentPathIndex]);
			if (DistToWaypoint <= WaypointAcceptanceRadius)
			{
				++CurrentPathIndex;
			}
			else
			{
				break;
			}
		}

		const FVector TargetPoint = ApproachPathPoints.IsValidIndex(CurrentPathIndex) ? ApproachPathPoints[CurrentPathIndex] : SlotLoc;
		const FVector MoveDir = (TargetPoint - OwnerLoc).GetSafeNormal2D();
		if (!MoveDir.IsNearlyZero())
		{
			const float Alpha = FMath::Clamp(DistToSlot2D / FMath::Max(1.0f, SlowdownDistance), 0.0f, 1.0f);
			const float InputScale = FMath::Lerp(MinApproachInputScale, 1.0f, Alpha);
			Character->AddMovementInput(MoveDir, InputScale);
		}

		if (FVector::Dist2D(OwnerLoc, LastProgressLocation) >= StuckMinMoveDistance)
		{
			LastProgressLocation = OwnerLoc;
			StuckTimer = 0.0f;
		}
		else
		{
			StuckTimer += DeltaTime;
			if (StuckTimer >= StuckTimeoutSeconds)
			{
				UE_LOG(LogTemp, Warning, TEXT("[Interaction] 自动走近卡住（%.2fs 未推进），已取消。"), StuckTimer);
				CancelInteraction();
				return;
			}
		}
		return;
	}

	// 已到达站位水平容忍区：停止位移并插值转向 Slot 朝向
	if (MoveComp)
	{
		MoveComp->bOrientRotationToMovement = false;
	}

	const FRotator CurRot = Character->GetActorRotation();
	const FRotator DesiredRot(CurRot.Pitch, TargetYaw, CurRot.Roll);
	const FRotator NewRot = FMath::RInterpTo(CurRot, DesiredRot, DeltaTime, FinalTurnInterpSpeed);
	Character->SetActorRotation(NewRot);

	const float UpdatedYawError = FMath::Abs(FMath::FindDeltaAngleDegrees(NewRot.Yaw, TargetYaw));
	if (UpdatedYawError <= ArrivalYawThreshold)
	{
		OnApproachArrived();
	}
}

void UInteractionComponent::OnApproachArrived()
{
	const AActor* Owner = GetOwner();
	const float FinalDist2D = Owner ? FVector::Dist2D(Owner->GetActorLocation(), ActiveSlotTransform.GetLocation()) : 0.0f;
	const float FinalYawErr = Owner
		? FMath::Abs(FMath::FindDeltaAngleDegrees(Owner->GetActorRotation().Yaw, ActiveSlotTransform.Rotator().Yaw))
		: 0.0f;

	UE_LOG(LogTemp, Log,
		TEXT("[Interaction] 到达站位准备播放！Target=%s DistErr=%.1fcm YawErr=%.1f°"),
		*GetNameSafe(ActiveTargetActor.Get()),
		FinalDist2D,
		FinalYawErr);

	StartInteractionPlayback();
}

void UInteractionComponent::StartInteractionPlayback()
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !ActiveTargetActor.IsValid() || !ActiveBehaviorDef.IsValid())
	{
		FinishInteraction(true);
		return;
	}

	// 交给 Root Motion / Motion Warping 接管朝向与位置
	Character->bUseControllerRotationYaw = false;
	if (UCharacterMovementComponent* MoveComp = Character->GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		MoveComp->bOrientRotationToMovement = false;
	}

	StashWeaponIfNeeded();
	CurrentState = EFarboundInteractionState::Playing;
	PlayingElapsedTime = 0.0f;

	if (TryStartContextualAnimation())
	{
		return;
	}

	if (TryStartFallbackMotionWarpingMontage())
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[Interaction] ContextualAnimation 与回退 Montage 均未能启动，中止交互。"));
	FinishInteraction(true);
}

bool UInteractionComponent::TryStartContextualAnimation()
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	AActor* TargetActor = ActiveTargetActor.Get();
	const UInteractionBehaviorDefinition* BehaviorDef = ActiveBehaviorDef.Get();
	if (!Character || !TargetActor || !BehaviorDef || BehaviorDef->ContextualAnimScene.IsNull())
	{
		return false;
	}

	UContextualAnimSceneAsset* SceneAsset = BehaviorDef->ContextualAnimScene.LoadSynchronous();
	UContextualAnimSceneActorComponent* PlayerCAComp = Character->FindComponentByClass<UContextualAnimSceneActorComponent>();
	UContextualAnimSceneActorComponent* TargetCAComp = TargetActor->FindComponentByClass<UContextualAnimSceneActorComponent>();
	if (!SceneAsset || !PlayerCAComp || !TargetCAComp)
	{
		return false;
	}

	if (TargetCAComp->IsInActiveScene())
	{
		TargetCAComp->OnLeftScene();
	}
	if (PlayerCAComp->IsInActiveScene())
	{
		PlayerCAComp->OnLeftScene();
	}

	const FName PrimaryRole = BehaviorDef->PrimaryRoleName.IsNone() ? SceneAsset->GetPrimaryRole() : BehaviorDef->PrimaryRoleName;
	const FName InteractorRole = BehaviorDef->InteractorRoleName.IsNone() ? FName(TEXT("Interactor")) : BehaviorDef->InteractorRoleName;

	TMap<FName, FContextualAnimSceneBindingContext> RoleMap;
	RoleMap.Add(PrimaryRole, FContextualAnimSceneBindingContext(TargetActor));
	RoleMap.Add(InteractorRole, FContextualAnimSceneBindingContext(Character));

	FContextualAnimSceneBindings Bindings;
	if (!UContextualAnimUtilities::BP_CreateContextualAnimSceneBindings(SceneAsset, RoleMap, Bindings))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Interaction] BP_CreateContextualAnimSceneBindings 失败（Scene=%s）。"),
			*GetNameSafe(SceneAsset));
		return false;
	}

	TArray<FContextualAnimWarpTarget> ExternalWarpTargets;
	const FName WarpName = BehaviorDef->WarpTargetName.IsNone() ? FName(TEXT("InteractSyncPoint")) : BehaviorDef->WarpTargetName;
	ExternalWarpTargets.Emplace(InteractorRole, WarpName, ActiveSlotTransform);

	BoundPlayerCAComp = PlayerCAComp;
	PlayerCAComp->OnLeftSceneDelegate.RemoveDynamic(this, &UInteractionComponent::HandleContextualAnimLeftScene);
	PlayerCAComp->OnLeftSceneDelegate.AddUniqueDynamic(this, &UInteractionComponent::HandleContextualAnimLeftScene);

	const bool bStarted = TargetCAComp->StartContextualAnimScene(Bindings, ExternalWarpTargets);
	if (!bStarted)
	{
		PlayerCAComp->OnLeftSceneDelegate.RemoveDynamic(this, &UInteractionComponent::HandleContextualAnimLeftScene);
		BoundPlayerCAComp.Reset();
		UE_LOG(LogTemp, Warning, TEXT("[Interaction] StartContextualAnimScene 返回 false。"));
		return false;
	}

	UE_LOG(LogTemp, Log, TEXT("[Interaction] M4 ContextualAnim 启动成功！Scene=%s WarpTarget=%s"),
		*GetNameSafe(SceneAsset), *WarpName.ToString());
	if (bDrawDebug && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(4001, 2.5f, FColor::Green,
			FString::Printf(TEXT("[Interaction] 同步交互播放中: %s"), *GetNameSafe(SceneAsset)));
	}
	return true;
}

bool UInteractionComponent::TryStartFallbackMotionWarpingMontage()
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	AActor* TargetActor = ActiveTargetActor.Get();
	const UInteractionBehaviorDefinition* BehaviorDef = ActiveBehaviorDef.Get();
	if (!Character || !TargetActor || !BehaviorDef)
	{
		return false;
	}

	UAnimMontage* CharMontage = BehaviorDef->CharacterMontage.LoadSynchronous();
	UAnimInstance* CharAnimInst = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (!CharMontage || !CharAnimInst)
	{
		return false;
	}

	const FName WarpName = BehaviorDef->WarpTargetName.IsNone() ? FName(TEXT("InteractSyncPoint")) : BehaviorDef->WarpTargetName;
	if (UMotionWarpingComponent* MWComp = Character->FindComponentByClass<UMotionWarpingComponent>())
	{
		MWComp->AddOrUpdateWarpTargetFromTransform(WarpName, ActiveSlotTransform);
		if (!MWComp->ContainsModifier(CharMontage, DefaultWarpStartTime, DefaultWarpEndTime))
		{
			URootMotionModifier_SkewWarp::AddRootMotionModifierSkewWarp(
				MWComp,
				CharMontage,
				DefaultWarpStartTime,
				DefaultWarpEndTime,
				WarpName,
				EWarpPointAnimProvider::None,
				FTransform::Identity,
				NAME_None,
				true,
				true,
				true,
				EMotionWarpRotationType::Default,
				EMotionWarpRotationMethod::Slerp);
		}
	}

	ActiveFallbackMontage = CharMontage;
	CharAnimInst->OnMontageBlendingOut.RemoveDynamic(this, &UInteractionComponent::HandleFallbackMontageBlendingOut);
	CharAnimInst->OnMontageBlendingOut.AddUniqueDynamic(this, &UInteractionComponent::HandleFallbackMontageBlendingOut);

	const float PlayedLength = CharAnimInst->Montage_Play(CharMontage, 1.0f);
	if (PlayedLength <= 0.0f)
	{
		CharAnimInst->OnMontageBlendingOut.RemoveDynamic(this, &UInteractionComponent::HandleFallbackMontageBlendingOut);
		ActiveFallbackMontage.Reset();
		return false;
	}

	if (const AInteractableSmartObjectActor* SmartActor = Cast<AInteractableSmartObjectActor>(TargetActor))
	{
		if (UAnimMontage* ObjMontage = BehaviorDef->ObjectMontage.LoadSynchronous())
		{
			if (USkeletalMeshComponent* PropMesh = SmartActor->GetPropMesh())
			{
				if (UAnimInstance* ObjAnimInst = PropMesh->GetAnimInstance())
				{
					ObjAnimInst->Montage_Play(ObjMontage, 1.0f);
				}
			}
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[Interaction] M3 回退 MotionWarping Montage 启动成功: %s"), *GetNameSafe(CharMontage));
	if (bDrawDebug && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(4001, 2.5f, FColor::Green,
			FString::Printf(TEXT("[Interaction] MotionWarping 播放中: %s"), *GetNameSafe(CharMontage)));
	}
	return true;
}

void UInteractionComponent::HandleContextualAnimLeftScene(UContextualAnimSceneActorComponent* SceneActorComponent)
{
	UE_LOG(LogTemp, Log, TEXT("[Interaction] ContextualAnim 场景结束回调触发。"));
	FinishInteraction(false);
}

void UInteractionComponent::HandleFallbackMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	if (!ActiveFallbackMontage.IsValid() || Montage == ActiveFallbackMontage.Get())
	{
		UE_LOG(LogTemp, Log, TEXT("[Interaction] 回退 Montage 结束回调（Interrupted=%d）。"), bInterrupted ? 1 : 0);
		FinishInteraction(bInterrupted);
	}
}

void UInteractionComponent::UpdateInteractHandIK(float DeltaTime)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* CharMesh = Character ? Character->GetMesh() : nullptr;
	ULyraAnimInstance* LyraAnimInst = CharMesh ? Cast<ULyraAnimInstance>(CharMesh->GetAnimInstance()) : nullptr;
	const UInteractionBehaviorDefinition* BehaviorDef = ActiveBehaviorDef.Get();

	if (!bEnableInteractHandIK || !LyraAnimInst || !BehaviorDef || BehaviorDef->HandIKSocketName.IsNone())
	{
		ClearInteractHandIK();
		return;
	}

	const AInteractableSmartObjectActor* SmartActor = Cast<AInteractableSmartObjectActor>(ActiveTargetActor.Get());
	FTransform SocketWorldTransform;
	if (!SmartActor || !SmartActor->GetHandIKSocketTransform(BehaviorDef->HandIKSocketName, SocketWorldTransform))
	{
		ClearInteractHandIK();
		return;
	}

	float CurveAlpha = 1.0f;
	if (!BehaviorDef->HandIKCurveName.IsNone())
	{
		CurveAlpha = FMath::Clamp(LyraAnimInst->GetCurveValue(BehaviorDef->HandIKCurveName), 0.0f, 1.0f);
	}

	float DistanceScale = 1.0f;
	if (CharMesh->DoesSocketExist(TEXT("hand_r")) && HandIKMaxErrorDistance > KINDA_SMALL_NUMBER)
	{
		const float HandToSocketDist = FVector::Dist(CharMesh->GetSocketLocation(TEXT("hand_r")), SocketWorldTransform.GetLocation());
		if (HandToSocketDist > HandIKMaxErrorDistance)
		{
			DistanceScale = FMath::Clamp(1.0f - (HandToSocketDist - HandIKMaxErrorDistance) / HandIKMaxErrorDistance, 0.0f, 1.0f);
		}
	}

	const float TargetAlpha = CurveAlpha * DistanceScale;
	CurrentHandIKAlpha = FMath::FInterpTo(CurrentHandIKAlpha, TargetAlpha, DeltaTime, HandIKAlphaInterpSpeed);
	if (CurrentHandIKAlpha < KINDA_SMALL_NUMBER && TargetAlpha < KINDA_SMALL_NUMBER)
	{
		CurrentHandIKAlpha = 0.0f;
	}

	FVector ShoulderRefLoc = Character->GetActorLocation() + FVector(0.0f, 0.0f, 50.0f);
	if (CharMesh->DoesSocketExist(TEXT("upperarm_r")))
	{
		ShoulderRefLoc = CharMesh->GetSocketLocation(TEXT("upperarm_r"));
	}
	const FVector JointTargetWorldLoc =
		ShoulderRefLoc + Character->GetActorTransform().TransformVectorNoScale(RightElbowJointTargetLocalOffset);

	LyraAnimInst->SetInteractRightHandIK(
		CurrentHandIKAlpha > KINDA_SMALL_NUMBER,
		SocketWorldTransform.GetLocation(),
		JointTargetWorldLoc,
		CurrentHandIKAlpha);

	if (bDrawDebug && CurrentHandIKAlpha > 0.01f && GetWorld())
	{
		DrawDebugSphere(GetWorld(), SocketWorldTransform.GetLocation(), 4.0f, 10, FColor::Magenta, false, 0.0f, 0, 1.5f);
		DrawDebugSphere(GetWorld(), JointTargetWorldLoc, 3.0f, 8, FColor::Orange, false, 0.0f, 0, 1.2f);
	}
}

void UInteractionComponent::ClearInteractHandIK()
{
	CurrentHandIKAlpha = 0.0f;
	if (const ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		if (USkeletalMeshComponent* CharMesh = Character->GetMesh())
		{
			if (ULyraAnimInstance* LyraAnimInst = Cast<ULyraAnimInstance>(CharMesh->GetAnimInstance()))
			{
				LyraAnimInst->ClearInteractRightHandIK();
			}
		}
	}
}

void UInteractionComponent::FinishInteraction(bool bInterrupted)
{
	ClearInteractHandIK();
	if (BoundPlayerCAComp.IsValid())
	{
		BoundPlayerCAComp->OnLeftSceneDelegate.RemoveDynamic(this, &UInteractionComponent::HandleContextualAnimLeftScene);
		BoundPlayerCAComp.Reset();
	}

	if (const ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		if (UAnimInstance* CharAnimInst = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr)
		{
			CharAnimInst->OnMontageBlendingOut.RemoveDynamic(this, &UInteractionComponent::HandleFallbackMontageBlendingOut);
		}
		if (UMotionWarpingComponent* MWComp = Character->FindComponentByClass<UMotionWarpingComponent>())
		{
			const FName WarpName = ActiveBehaviorDef.IsValid() && !ActiveBehaviorDef->WarpTargetName.IsNone()
				? ActiveBehaviorDef->WarpTargetName
				: FName(TEXT("InteractSyncPoint"));
			MWComp->RemoveWarpTarget(WarpName);
		}
	}

	ActiveFallbackMontage.Reset();

	if (!bInterrupted)
	{
		if (AInteractableSmartObjectActor* SmartActor = Cast<AInteractableSmartObjectActor>(ActiveTargetActor.Get()))
		{
			SmartActor->ToggleOpenState();
		}
	}

	ReleaseClaimedSlot();
}

void UInteractionComponent::NotifyPlayerMovementInput(const FVector2D& MoveAxis)
{
	if (CurrentState == EFarboundInteractionState::Approaching && MoveAxis.SizeSquared() > 0.04f)
	{
		UE_LOG(LogTemp, Log, TEXT("[Interaction] 检测到玩家移动输入，打断自动走近。"));
		CancelInteraction();
	}
}

void UInteractionComponent::NotifyPlayerJumpInput()
{
	if (CurrentState == EFarboundInteractionState::Approaching)
	{
		UE_LOG(LogTemp, Log, TEXT("[Interaction] 检测到玩家跳跃输入，打断自动走近。"));
		CancelInteraction();
	}
}

void UInteractionComponent::CancelInteraction()
{
	if (CurrentState == EFarboundInteractionState::Playing)
	{
		if (BoundPlayerCAComp.IsValid() && BoundPlayerCAComp->IsInActiveScene())
		{
			BoundPlayerCAComp->EarlyOutContextualAnimScene(true);
		}
		FinishInteraction(true);
	}
	else
	{
		ReleaseClaimedSlot();
	}

	if (bDrawDebug && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(4001, 2.0f, FColor::Orange, TEXT("[Interaction] 已取消并恢复控制"));
	}
}

void UInteractionComponent::ReleaseClaimedSlot()
{
	ClearInteractHandIK();
	RestoreWeaponIfNeeded();
	RestoreCharacterMovementSettings();

	if (ActiveClaimHandle.IsValid())
	{
		if (USmartObjectSubsystem* SmartObjectSubsystem = USmartObjectSubsystem::GetCurrent(GetWorld()))
		{
			SmartObjectSubsystem->MarkSlotAsFree(ActiveClaimHandle);
		}
		UE_LOG(LogTemp, Log, TEXT("[Interaction] 已释放目标 %s 的 Slot。"), *GetNameSafe(ActiveTargetActor.Get()));
	}

	ActiveClaimHandle.Invalidate();
	ActiveTargetActor.Reset();
	ActiveSlotTransform = FTransform::Identity;
	ActiveBehaviorDef.Reset();
	ApproachPathPoints.Reset();
	CurrentPathIndex = 0;
	ApproachElapsedTime = 0.0f;
	StuckTimer = 0.0f;
	PlayingElapsedTime = 0.0f;
	CurrentState = EFarboundInteractionState::Idle;
}
