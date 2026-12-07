#include "FarboundInteractionSetupCommandlet.h"

#include "Animation/AnimBlueprint.h"
#include "Animation/AnimBlueprintGeneratedClass.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AnimGraphNode_ComponentToLocalSpace.h"
#include "AnimGraphNode_LocalToComponentSpace.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_Slot.h"
#include "AnimGraphNode_TwoBoneIK.h"
#include "AnimNotifyState_MotionWarping.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SkeletalMeshComponent.h"
#include "ContextualAnimSceneAsset.h"
#include "ContextualAnimTypes.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraph/EdGraphSchema.h"
#include "EditorAssetLibrary.h"
#include "Engine/Blueprint.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Factories/AnimBlueprintFactory.h"
#include "Interaction/InteractableSmartObjectActor.h"
#include "Interaction/InteractionBehaviorDefinition.h"
#include "K2Node_VariableGet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "RootMotionModifier_SkewWarp.h"
#include "SmartObjectDefinition.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogFarboundInteractionSetup, Log, All);

UFarboundInteractionSetupCommandlet::UFarboundInteractionSetupCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

namespace
{
	template <typename TAsset>
	TAsset* CreateOrLoadDataAsset(const FString& PackagePath, const FString& AssetName)
	{
		const FString FullObjectPath = FString::Printf(TEXT("%s/%s.%s"), *PackagePath, *AssetName, *AssetName);
		if (UEditorAssetLibrary::DoesAssetExist(FullObjectPath))
		{
			if (TAsset* Existing = LoadObject<TAsset>(nullptr, *FullObjectPath))
			{
				return Existing;
			}
		}

		const FString PackageName = FString::Printf(TEXT("%s/%s"), *PackagePath, *AssetName);
		UPackage* Package = CreatePackage(*PackageName);
		if (!Package)
		{
			return nullptr;
		}

		TAsset* Created = NewObject<TAsset>(Package, TAsset::StaticClass(), FName(*AssetName), RF_Public | RF_Standalone);
		if (Created)
		{
			FAssetRegistryModule::AssetCreated(Created);
			Package->MarkPackageDirty();
		}
		return Created;
	}

	UEdGraphPin* FindFirstPinByDirection(UEdGraphNode* Node, EEdGraphPinDirection Direction)
	{
		if (!Node)
		{
			return nullptr;
		}
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && Pin->Direction == Direction)
			{
				return Pin;
			}
		}
		return nullptr;
	}

	UEdGraph* FindAnimGraph(UAnimBlueprint* AnimBP)
	{
		if (!AnimBP)
		{
			return nullptr;
		}
		TArray<UEdGraph*> Graphs;
		AnimBP->GetAllGraphs(Graphs);
		for (UEdGraph* G : Graphs)
		{
			if (G && G->GetFName() == TEXT("AnimGraph"))
			{
				return G;
			}
		}
		return nullptr;
	}

	UK2Node_VariableGet* SpawnSelfVarGetNode(UEdGraph* Graph, const FName VarName, int32 PosX, int32 PosY)
	{
		FGraphNodeCreator<UK2Node_VariableGet> Creator(*Graph);
		UK2Node_VariableGet* VarNode = Creator.CreateNode();
		VarNode->VariableReference.SetSelfMember(VarName);
		VarNode->NodePosX = PosX;
		VarNode->NodePosY = PosY;
		Creator.Finalize();
		return VarNode;
	}
}

int32 UFarboundInteractionSetupCommandlet::Main(const FString& Params)
{
	// 1. 开启 AS_Locker_100cm_Open_R 的 RootMotion
	const FString AnimSeqPath = TEXT("/Game/FARBOUND/Interaction/Animations/AS_Locker_100cm_Open_R.AS_Locker_100cm_Open_R");
	UAnimSequence* CharAnimSeq = LoadObject<UAnimSequence>(nullptr, *AnimSeqPath);
	if (!CharAnimSeq)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("加载角色动画失败：%s"), *AnimSeqPath);
		return 1;
	}

	CharAnimSeq->Modify();
	CharAnimSeq->bEnableRootMotion = true;
	CharAnimSeq->PostEditChange();
	if (!UEditorAssetLibrary::SaveLoadedAsset(CharAnimSeq, false))
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("保存 AS_Locker_100cm_Open_R 失败"));
		return 1;
	}
	UE_LOG(LogFarboundInteractionSetup, Log, TEXT("[1/6] 已开启 RootMotion：%s"), *AnimSeqPath);

	// 2. 为 AM_Locker_100cm_Open_R 挂载 MotionWarping SkewWarp NotifyState
	const FString CharMontagePath = TEXT("/Game/FARBOUND/Interaction/Animations/AM_Locker_100cm_Open_R.AM_Locker_100cm_Open_R");
	UAnimMontage* CharMontage = LoadObject<UAnimMontage>(nullptr, *CharMontagePath);
	if (!CharMontage)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("加载角色 Montage 失败：%s"), *CharMontagePath);
		return 1;
	}

	CharMontage->Modify();
	CharMontage->Notifies.RemoveAll([](const FAnimNotifyEvent& Event)
	{
		return Event.NotifyStateClass != nullptr && Event.NotifyStateClass->IsA<UAnimNotifyState_MotionWarping>();
	});

	UAnimNotifyState_MotionWarping* MWNotifyState = NewObject<UAnimNotifyState_MotionWarping>(CharMontage);
	URootMotionModifier_SkewWarp* SkewWarp = NewObject<URootMotionModifier_SkewWarp>(MWNotifyState);
	SkewWarp->WarpTargetName = TEXT("InteractSyncPoint");
	SkewWarp->bWarpTranslation = true;
	SkewWarp->bIgnoreZAxis = true;
	SkewWarp->bWarpToFeetLocation = true;
	SkewWarp->bWarpRotation = true;
	SkewWarp->RotationType = EMotionWarpRotationType::Default;
	SkewWarp->RotationMethod = EMotionWarpRotationMethod::Slerp;
	MWNotifyState->RootMotionModifier = SkewWarp;

	FAnimNotifyEvent NewEvent;
	NewEvent.NotifyName = TEXT("MotionWarping_InteractSyncPoint");
	NewEvent.NotifyStateClass = MWNotifyState;
	NewEvent.Link(CharMontage, 0.0f);
	NewEvent.SetTime(0.0f);
	NewEvent.SetDuration(0.55f);
	NewEvent.TrackIndex = 0;

	CharMontage->Notifies.Add(NewEvent);
	CharMontage->SortNotifies();
	CharMontage->RefreshCacheData();
	CharMontage->PostEditChange();
	if (!UEditorAssetLibrary::SaveLoadedAsset(CharMontage, false))
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("保存 AM_Locker_100cm_Open_R 失败"));
		return 1;
	}
	UE_LOG(LogFarboundInteractionSetup, Log, TEXT("[2/6] 已挂载 MotionWarping NotifyState (0.00s ~ 0.55s)"));

	// 3. 创建抽屉 ABP_Locker_100cm（DefaultSlot -> OutputPose）并绑定到 BP_LockerTest，同时微调 Socket_Handle_R
	const FString LockerSkelPath = TEXT("/Game/FreeSampleAnimationSet/Demo/Meshes/StorageUnitsSet/LockerSingleKnob/100cm/Mesh/SKM_LockerSingleKnob_100cm_Skeleton.SKM_LockerSingleKnob_100cm_Skeleton");
	const FString LockerMeshPath = TEXT("/Game/FreeSampleAnimationSet/Demo/Meshes/StorageUnitsSet/LockerSingleKnob/100cm/Mesh/SKM_LockerSingleKnob_100cm.SKM_LockerSingleKnob_100cm");
	USkeleton* LockerSkel = LoadObject<USkeleton>(nullptr, *LockerSkelPath);
	USkeletalMesh* LockerMesh = LoadObject<USkeletalMesh>(nullptr, *LockerMeshPath);
	if (!LockerSkel || !LockerMesh)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("加载抽屉骨架或网格失败"));
		return 1;
	}

	if (USkeletalMeshSocket* HandleSocket = LockerMesh->FindSocket(TEXT("Socket_Handle_R")))
	{
		HandleSocket->Modify();
		HandleSocket->RelativeLocation = FVector(2.6f, 1.1f, -0.3f);
		HandleSocket->RelativeRotation = FRotator::ZeroRotator;
		LockerMesh->Modify();
		if (!UEditorAssetLibrary::SaveLoadedAsset(LockerMesh, false))
		{
			UE_LOG(LogFarboundInteractionSetup, Error, TEXT("保存 SKM_LockerSingleKnob_100cm Socket 偏移失败"));
			return 1;
		}
	}

	const FString LockerABPPackagePath = TEXT("/Game/FARBOUND/Interaction/Props/ABP_Locker_100cm");
	const FString LockerABPObjectPath = LockerABPPackagePath + TEXT(".ABP_Locker_100cm");
	UAnimBlueprint* LockerABP = LoadObject<UAnimBlueprint>(nullptr, *LockerABPObjectPath);
	if (!LockerABP)
	{
		UPackage* Pkg = CreatePackage(*LockerABPPackagePath);
		UAnimBlueprintFactory* Factory = NewObject<UAnimBlueprintFactory>();
		Factory->BlueprintType = BPTYPE_Normal;
		Factory->ParentClass = UAnimInstance::StaticClass();
		Factory->TargetSkeleton = LockerSkel;
		Factory->PreviewSkeletalMesh = LockerMesh;
		LockerABP = Cast<UAnimBlueprint>(Factory->FactoryCreateNew(
			UAnimBlueprint::StaticClass(), Pkg, TEXT("ABP_Locker_100cm"), RF_Public | RF_Standalone, nullptr, GWarn));
		if (LockerABP)
		{
			FAssetRegistryModule::AssetCreated(LockerABP);
			Pkg->MarkPackageDirty();
		}
	}

	if (!LockerABP)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("创建/加载 ABP_Locker_100cm 失败"));
		return 1;
	}

	UEdGraph* LockerAnimGraph = FindAnimGraph(LockerABP);
	if (!LockerAnimGraph)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("在 ABP_Locker_100cm 中找不到 AnimGraph"));
		return 1;
	}

	UAnimGraphNode_Root* LockerRootNode = nullptr;
	UAnimGraphNode_Slot* LockerSlotNode = nullptr;
	for (UEdGraphNode* Node : LockerAnimGraph->Nodes)
	{
		if (UAnimGraphNode_Root* CandidateRoot = Cast<UAnimGraphNode_Root>(Node))
		{
			LockerRootNode = CandidateRoot;
		}
		else if (UAnimGraphNode_Slot* CandidateSlot = Cast<UAnimGraphNode_Slot>(Node))
		{
			LockerSlotNode = CandidateSlot;
		}
	}

	if (!LockerRootNode)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("ABP_Locker_100cm AnimGraph 中缺少 UAnimGraphNode_Root"));
		return 1;
	}

	if (!LockerSlotNode)
	{
		FGraphNodeCreator<UAnimGraphNode_Slot> Creator(*LockerAnimGraph);
		LockerSlotNode = Creator.CreateNode();
		LockerSlotNode->NodePosX = LockerRootNode->NodePosX - 300;
		LockerSlotNode->NodePosY = LockerRootNode->NodePosY;
		LockerSlotNode->Node.SlotName = TEXT("DefaultSlot");
		Creator.Finalize();
	}
	else
	{
		LockerSlotNode->Modify();
		LockerSlotNode->Node.SlotName = TEXT("DefaultSlot");
	}

	UEdGraphPin* SlotOutPin = FindFirstPinByDirection(LockerSlotNode, EGPD_Output);
	UEdGraphPin* LockerRootInPin = FindFirstPinByDirection(LockerRootNode, EGPD_Input);
	if (!SlotOutPin || !LockerRootInPin || !LockerAnimGraph->GetSchema()->TryCreateConnection(SlotOutPin, LockerRootInPin))
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("连接 ABP_Locker_100cm Slot -> Root 失败"));
		return 1;
	}

	FKismetEditorUtilities::CompileBlueprint(LockerABP);
	if (!UEditorAssetLibrary::SaveLoadedAsset(LockerABP, false))
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("保存 ABP_Locker_100cm 失败"));
		return 1;
	}

	const FString BPLockerPath = TEXT("/Game/FARBOUND/Interaction/Props/BP_LockerTest.BP_LockerTest");
	UBlueprint* BPLocker = LoadObject<UBlueprint>(nullptr, *BPLockerPath);
	if (!BPLocker || !BPLocker->GeneratedClass)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("加载 BP_LockerTest 失败：%s"), *BPLockerPath);
		return 1;
	}
	if (AInteractableSmartObjectActor* LockerCDO = Cast<AInteractableSmartObjectActor>(BPLocker->GeneratedClass->GetDefaultObject()))
	{
		if (USkeletalMeshComponent* PropMesh = LockerCDO->GetPropMesh())
		{
			PropMesh->Modify();
			PropMesh->SetAnimInstanceClass(LockerABP->GeneratedClass);
		}
	}
	FKismetEditorUtilities::CompileBlueprint(BPLocker);
	if (!UEditorAssetLibrary::SaveLoadedAsset(BPLocker, false))
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("保存 BP_LockerTest 失败"));
		return 1;
	}
	UE_LOG(LogFarboundInteractionSetup, Log, TEXT("[3/6] 已微调 Socket_Handle_R 并更新 ABP_Locker_100cm / BP_LockerTest"));

	// 4. 创建/修正 CAR_Locker_100cm 与 CAS_Locker_100cm_Open（Yaw=180° + PreviewData）并预计算对齐轨道
	const FString ContextualDir = TEXT("/Game/FARBOUND/Interaction/ContextualAnim");
	UContextualAnimRolesAsset* RolesAsset = CreateOrLoadDataAsset<UContextualAnimRolesAsset>(ContextualDir, TEXT("CAR_Locker_100cm"));
	UContextualAnimSceneAsset* SceneAsset = CreateOrLoadDataAsset<UContextualAnimSceneAsset>(ContextualDir, TEXT("CAS_Locker_100cm_Open"));
	const FString LockerMontagePath = TEXT("/Game/FARBOUND/Interaction/Props/AM_LockerMesh_100cm_Open_R.AM_LockerMesh_100cm_Open_R");
	UAnimMontage* LockerMontage = LoadObject<UAnimMontage>(nullptr, *LockerMontagePath);
	const FString SimpleMannyPath = TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple");
	USkeletalMesh* SimpleMannyMesh = LoadObject<USkeletalMesh>(nullptr, *SimpleMannyPath);
	if (!RolesAsset || !SceneAsset || !LockerMontage || !SimpleMannyMesh)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("创建 ContextualAnim 资产或加载关联网格/Montage 失败"));
		return 1;
	}

	RolesAsset->Modify();
	RolesAsset->Roles.Reset();
	{
		FContextualAnimRoleDefinition LockerRole;
		LockerRole.Name = TEXT("Locker");
		LockerRole.bIsCharacter = false;
		LockerRole.MeshToComponent = FTransform::Identity;
		RolesAsset->Roles.Add(LockerRole);

		FContextualAnimRoleDefinition InteractorRole;
		InteractorRole.Name = TEXT("Interactor");
		InteractorRole.bIsCharacter = true;
		InteractorRole.PreviewCapsuleHalfHeight = 96.0f;
		InteractorRole.PreviewCapsuleRadius = 42.0f;
		InteractorRole.MeshToComponent = FTransform(FRotator(0.0f, -90.0f, 0.0f), FVector(0.0f, 0.0f, -96.0f));
		RolesAsset->Roles.Add(InteractorRole);
	}
	RolesAsset->PostEditChange();
	if (!UEditorAssetLibrary::SaveLoadedAsset(RolesAsset, false))
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("保存 CAR_Locker_100cm 失败"));
		return 1;
	}

	SceneAsset->Modify();
	if (FObjectPropertyBase* RolesProp = FindFProperty<FObjectPropertyBase>(UContextualAnimSceneAsset::StaticClass(), TEXT("RolesAsset")))
	{
		RolesProp->SetObjectPropertyValue_InContainer(SceneAsset, RolesAsset);
	}
	if (FNameProperty* PrimaryRoleProp = FindFProperty<FNameProperty>(UContextualAnimSceneAsset::StaticClass(), TEXT("PrimaryRole")))
	{
		PrimaryRoleProp->SetPropertyValue_InContainer(SceneAsset, FName(TEXT("Locker")));
	}

#if WITH_EDITORONLY_DATA
	if (FArrayProperty* PreviewProp = FindFProperty<FArrayProperty>(UContextualAnimSceneAsset::StaticClass(), TEXT("OverridePreviewData")))
	{
		FScriptArrayHelper PreviewArray(PreviewProp, PreviewProp->ContainerPtrToValuePtr<void>(SceneAsset));
		PreviewArray.EmptyValues();
		PreviewArray.AddValues(2);

		FContextualAnimActorPreviewData* LockerPreview = reinterpret_cast<FContextualAnimActorPreviewData*>(PreviewArray.GetRawPtr(0));
		LockerPreview->Role = TEXT("Locker");
		LockerPreview->Type = EContextualAnimActorPreviewType::SkeletalMesh;
		LockerPreview->PreviewSkeletalMesh = LockerMesh;
		LockerPreview->PreviewAnimInstance = LockerABP->GeneratedClass;

		FContextualAnimActorPreviewData* CharPreview = reinterpret_cast<FContextualAnimActorPreviewData*>(PreviewArray.GetRawPtr(1));
		CharPreview->Role = TEXT("Interactor");
		CharPreview->Type = EContextualAnimActorPreviewType::SkeletalMesh;
		CharPreview->PreviewSkeletalMesh = SimpleMannyMesh;
	}
#endif

	FArrayProperty* SectionsProp = FindFProperty<FArrayProperty>(UContextualAnimSceneAsset::StaticClass(), TEXT("Sections"));
	if (!SectionsProp)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("找不到 UContextualAnimSceneAsset::Sections 属性"));
		return 1;
	}

	FScriptArrayHelper SectionsArray(SectionsProp, SectionsProp->ContainerPtrToValuePtr<void>(SceneAsset));
	SectionsArray.EmptyValues();
	SectionsArray.AddValue();
	void* SectionPtr = SectionsArray.GetRawPtr(0);
	UScriptStruct* SectionStruct = CastFieldChecked<FStructProperty>(SectionsProp->Inner)->Struct;

	if (FNameProperty* SecNameProp = FindFProperty<FNameProperty>(SectionStruct, TEXT("Name")))
	{
		SecNameProp->SetPropertyValue_InContainer(SectionPtr, FName(TEXT("Default")));
	}
	if (FBoolProperty* SyncProp = FindFProperty<FBoolProperty>(SectionStruct, TEXT("bSyncAnimations")))
	{
		SyncProp->SetPropertyValue_InContainer(SectionPtr, true);
	}
	if (FArrayProperty* WarpDefsProp = FindFProperty<FArrayProperty>(SectionStruct, TEXT("WarpPointDefinitions")))
	{
		FScriptArrayHelper WarpDefsArray(WarpDefsProp, WarpDefsProp->ContainerPtrToValuePtr<void>(SectionPtr));
		WarpDefsArray.EmptyValues();
		WarpDefsArray.AddValue();
		FContextualAnimWarpPointDefinition* WarpDef = reinterpret_cast<FContextualAnimWarpPointDefinition*>(WarpDefsArray.GetRawPtr(0));
		WarpDef->WarpTargetName = TEXT("InteractSyncPoint");
		WarpDef->Mode = EContextualAnimWarpPointDefinitionMode::PrimaryActor;
	}
	if (FArrayProperty* AnimSetsProp = FindFProperty<FArrayProperty>(SectionStruct, TEXT("AnimSets")))
	{
		FScriptArrayHelper AnimSetsArray(AnimSetsProp, AnimSetsProp->ContainerPtrToValuePtr<void>(SectionPtr));
		AnimSetsArray.EmptyValues();
		AnimSetsArray.AddValue();
		FContextualAnimSet* AnimSet = reinterpret_cast<FContextualAnimSet*>(AnimSetsArray.GetRawPtr(0));
		AnimSet->Name = TEXT("Open_R");
		AnimSet->RandomWeight = 1.0f;

		FContextualAnimTrack LockerTrack;
		LockerTrack.Role = TEXT("Locker");
		LockerTrack.Animation = LockerMontage;
		LockerTrack.bChangeMovementMode = false;
		LockerTrack.bControlCharacterRotation = false;
		LockerTrack.MeshToScene = FTransform::Identity;
		LockerTrack.SectionIdx = 0;
		LockerTrack.AnimSetIdx = 0;
		LockerTrack.AnimTrackIdx = 0;
		AnimSet->Tracks.Add(LockerTrack);

		FContextualAnimTrack InteractorTrack;
		InteractorTrack.Role = TEXT("Interactor");
		InteractorTrack.Animation = CharMontage;
		InteractorTrack.bChangeMovementMode = true;
		InteractorTrack.MovementMode = EMovementMode::MOVE_Walking;
		InteractorTrack.bControlCharacterRotation = true;
		// Mesh +Y 对齐抽屉 -Y（人物面对抽屉），因此在 Scene 中 Mesh 旋转 Yaw = 180°
		InteractorTrack.MeshToScene = FTransform(FRotator(0.0f, 180.0f, 0.0f), FVector(0.0f, 113.0f, 0.0f));
		InteractorTrack.SectionIdx = 0;
		InteractorTrack.AnimSetIdx = 0;
		InteractorTrack.AnimTrackIdx = 1;
		AnimSet->Tracks.Add(InteractorTrack);
	}

	SceneAsset->PrecomputeData();
	SceneAsset->PostEditChange();
	if (!UEditorAssetLibrary::SaveLoadedAsset(SceneAsset, false))
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("保存 CAS_Locker_100cm_Open 失败"));
		return 1;
	}
	UE_LOG(LogFarboundInteractionSetup, Log, TEXT("[4/6] 已修正 CAS_Locker_100cm_Open MeshToScene(Yaw=180) 与 PreviewData（HasValidData=%d）"),
		SceneAsset->HasValidData() ? 1 : 0);

	// 5. 回写 SO_Locker_100cm 的 InteractionBehaviorDefinition
	const FString SOPath = TEXT("/Game/FARBOUND/Interaction/SmartObjects/SO_Locker_100cm.SO_Locker_100cm");
	USmartObjectDefinition* SODef = LoadObject<USmartObjectDefinition>(nullptr, *SOPath);
	if (!SODef)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("加载 SO_Locker_100cm 失败：%s"), *SOPath);
		return 1;
	}

	SODef->Modify();
	bool bUpdatedBehavior = false;
	if (FArrayProperty* DefaultBehProp = FindFProperty<FArrayProperty>(USmartObjectDefinition::StaticClass(), TEXT("DefaultBehaviorDefinitions")))
	{
		FScriptArrayHelper BehArray(DefaultBehProp, DefaultBehProp->ContainerPtrToValuePtr<void>(SODef));
		FObjectPropertyBase* ObjProp = CastFieldChecked<FObjectPropertyBase>(DefaultBehProp->Inner);
		for (int32 Idx = 0; Idx < BehArray.Num(); ++Idx)
		{
			UObject* BehObj = ObjProp->GetObjectPropertyValue(BehArray.GetRawPtr(Idx));
			if (UInteractionBehaviorDefinition* InteractBeh = Cast<UInteractionBehaviorDefinition>(BehObj))
			{
				InteractBeh->Modify();
				InteractBeh->ContextualAnimScene = SceneAsset;
				InteractBeh->PrimaryRoleName = TEXT("Locker");
				InteractBeh->InteractorRoleName = TEXT("Interactor");
				InteractBeh->WarpTargetName = TEXT("InteractSyncPoint");
				bUpdatedBehavior = true;
			}
		}
	}

	if (!bUpdatedBehavior)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("在 SO_Locker_100cm 中未找到 UInteractionBehaviorDefinition"));
		return 1;
	}

	SODef->PostEditChange();
	if (!UEditorAssetLibrary::SaveLoadedAsset(SODef, false))
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("保存 SO_Locker_100cm 失败"));
		return 1;
	}
	UE_LOG(LogFarboundInteractionSetup, Log, TEXT("[5/6] 已将 CAS_Locker_100cm_Open 关联到 SO_Locker_100cm"));

	// 6. 在 ABP_Mannequin_Base 的 AnimGraph 幂等接入后置右手 TwoBoneIK（M5）
	const FString MainABPPath = TEXT("/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base.ABP_Mannequin_Base");
	UAnimBlueprint* MainABP = LoadObject<UAnimBlueprint>(nullptr, *MainABPPath);
	if (!MainABP)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("加载 ABP_Mannequin_Base 失败：%s"), *MainABPPath);
		return 1;
	}

	UEdGraph* MainAnimGraph = FindAnimGraph(MainABP);
	if (!MainAnimGraph)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("在 ABP_Mannequin_Base 中找不到 AnimGraph"));
		return 1;
	}

	UAnimGraphNode_Root* MainRootNode = nullptr;
	UAnimGraphNode_TwoBoneIK* ExistingIKNode = nullptr;
	const FString IKNodeMarker = TEXT("Farbound_InteractRightHandIK");

	for (UEdGraphNode* Node : MainAnimGraph->Nodes)
	{
		if (UAnimGraphNode_Root* CandidateRoot = Cast<UAnimGraphNode_Root>(Node))
		{
			MainRootNode = CandidateRoot;
		}
		else if (UAnimGraphNode_TwoBoneIK* CandidateIK = Cast<UAnimGraphNode_TwoBoneIK>(Node))
		{
			if (CandidateIK->NodeComment == IKNodeMarker)
			{
				ExistingIKNode = CandidateIK;
			}
		}
	}

	if (!MainRootNode)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("ABP_Mannequin_Base 缺少 UAnimGraphNode_Root"));
		return 1;
	}

	if (!ExistingIKNode)
	{
		UEdGraphPin* RootInPin = FindFirstPinByDirection(MainRootNode, EGPD_Input);
		if (!RootInPin || RootInPin->LinkedTo.Num() == 0)
		{
			UE_LOG(LogFarboundInteractionSetup, Error, TEXT("ABP_Mannequin_Base Root 输入引脚没有上游连接"));
			return 1;
		}

		UEdGraphPin* UpstreamOutPin = RootInPin->LinkedTo[0];
		MainAnimGraph->Modify();
		RootInPin->BreakAllPinLinks();

		const int32 BaseX = MainRootNode->NodePosX;
		const int32 BaseY = MainRootNode->NodePosY;

		FGraphNodeCreator<UAnimGraphNode_LocalToComponentSpace> L2CCreator(*MainAnimGraph);
		UAnimGraphNode_LocalToComponentSpace* L2CNode = L2CCreator.CreateNode();
		L2CNode->NodePosX = BaseX - 780;
		L2CNode->NodePosY = BaseY;
		L2CCreator.Finalize();

		FGraphNodeCreator<UAnimGraphNode_TwoBoneIK> IKCreator(*MainAnimGraph);
		UAnimGraphNode_TwoBoneIK* IKNode = IKCreator.CreateNode();
		IKNode->NodeComment = IKNodeMarker;
		IKNode->NodePosX = BaseX - 520;
		IKNode->NodePosY = BaseY;
		IKNode->Node.IKBone.BoneName = TEXT("hand_r");
		IKNode->Node.EffectorLocationSpace = BCS_WorldSpace;
		IKNode->Node.JointTargetLocationSpace = BCS_WorldSpace;
		IKNode->Node.bTakeRotationFromEffectorSpace = false;
		IKNode->Node.bMaintainEffectorRelRot = false;
		IKNode->Node.bAllowStretching = false;
		IKCreator.Finalize();

		FGraphNodeCreator<UAnimGraphNode_ComponentToLocalSpace> C2LCreator(*MainAnimGraph);
		UAnimGraphNode_ComponentToLocalSpace* C2LNode = C2LCreator.CreateNode();
		C2LNode->NodePosX = BaseX - 240;
		C2LNode->NodePosY = BaseY;
		C2LCreator.Finalize();

		UK2Node_VariableGet* LocGetNode = SpawnSelfVarGetNode(MainAnimGraph, TEXT("InteractRightHandIKLocation"), BaseX - 780, BaseY + 140);
		UK2Node_VariableGet* JointGetNode = SpawnSelfVarGetNode(MainAnimGraph, TEXT("InteractRightHandJointTargetLocation"), BaseX - 780, BaseY + 210);
		UK2Node_VariableGet* AlphaGetNode = SpawnSelfVarGetNode(MainAnimGraph, TEXT("InteractRightHandIKAlpha"), BaseX - 780, BaseY + 280);

		const UEdGraphSchema* Schema = MainAnimGraph->GetSchema();
		UEdGraphPin* L2CIn = FindFirstPinByDirection(L2CNode, EGPD_Input);
		UEdGraphPin* L2COut = FindFirstPinByDirection(L2CNode, EGPD_Output);
		UEdGraphPin* IKPoseIn = IKNode->FindPin(TEXT("ComponentPose"), EGPD_Input);
		UEdGraphPin* IKPoseOut = FindFirstPinByDirection(IKNode, EGPD_Output);
		UEdGraphPin* C2LIn = FindFirstPinByDirection(C2LNode, EGPD_Input);
		UEdGraphPin* C2LOut = FindFirstPinByDirection(C2LNode, EGPD_Output);

		UEdGraphPin* EffPin = IKNode->FindPin(TEXT("EffectorLocation"), EGPD_Input);
		UEdGraphPin* JointPin = IKNode->FindPin(TEXT("JointTargetLocation"), EGPD_Input);
		UEdGraphPin* AlphaPin = IKNode->FindPin(TEXT("Alpha"), EGPD_Input);

		UEdGraphPin* LocOut = FindFirstPinByDirection(LocGetNode, EGPD_Output);
		UEdGraphPin* JointOut = FindFirstPinByDirection(JointGetNode, EGPD_Output);
		UEdGraphPin* AlphaOut = FindFirstPinByDirection(AlphaGetNode, EGPD_Output);

		const bool bPoseWired =
			L2CIn && L2COut && IKPoseIn && IKPoseOut && C2LIn && C2LOut &&
			Schema->TryCreateConnection(UpstreamOutPin, L2CIn) &&
			Schema->TryCreateConnection(L2COut, IKPoseIn) &&
			Schema->TryCreateConnection(IKPoseOut, C2LIn) &&
			Schema->TryCreateConnection(C2LOut, RootInPin);

		const bool bDataWired =
			EffPin && JointPin && AlphaPin && LocOut && JointOut && AlphaOut &&
			Schema->TryCreateConnection(LocOut, EffPin) &&
			Schema->TryCreateConnection(JointOut, JointPin) &&
			Schema->TryCreateConnection(AlphaOut, AlphaPin);

		if (!bPoseWired || !bDataWired)
		{
			UE_LOG(LogFarboundInteractionSetup, Error, TEXT("ABP_Mannequin_Base TwoBoneIK 引脚连线失败（Pose=%d, Data=%d）"),
				bPoseWired ? 1 : 0, bDataWired ? 1 : 0);
			return 1;
		}
	}
	else
	{
		ExistingIKNode->Modify();
		ExistingIKNode->Node.IKBone.BoneName = TEXT("hand_r");
		ExistingIKNode->Node.EffectorLocationSpace = BCS_WorldSpace;
		ExistingIKNode->Node.JointTargetLocationSpace = BCS_WorldSpace;
		ExistingIKNode->Node.bTakeRotationFromEffectorSpace = false;
		ExistingIKNode->Node.bMaintainEffectorRelRot = false;
		ExistingIKNode->Node.bAllowStretching = false;
	}

	FKismetEditorUtilities::CompileBlueprint(MainABP);
	if (MainABP->Status == BS_Error)
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("ABP_Mannequin_Base 编译失败（Status=BS_Error），中止保存以保护原资产！"));
		return 1;
	}

	if (!UEditorAssetLibrary::SaveLoadedAsset(MainABP, false))
	{
		UE_LOG(LogFarboundInteractionSetup, Error, TEXT("保存 ABP_Mannequin_Base 失败"));
		return 1;
	}
	UE_LOG(LogFarboundInteractionSetup, Log, TEXT("[6/6] 已在 ABP_Mannequin_Base 接入右手 TwoBoneIK 并编译保存成功（Status=%d）"),
		static_cast<int32>(MainABP->Status));

	return 0;
}
