// 工程初始化工具实现。

#include "FarboundSetupCommandlet.h"

#include "Animation/AnimInstance.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Character/FarboundCharacter.h"
#include "EditorAssetLibrary.h"
#include "Engine/Blueprint.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "FarboundGameMode.h"
#include "Game/FarboundGameState.h"
#include "IAssetTools.h"
#include "InputEditorModule.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "Player/FarboundPlayerController.h"
#include "Player/FarboundPlayerState.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogFarboundSetup, Log, All);

UFarboundSetupCommandlet::UFarboundSetupCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

namespace
{
	FString GetParamValue(const FString& Params, const TCHAR* Key)
	{
		const FString Token = FString::Printf(TEXT("-%s="), Key);
		int32 Index = Params.Find(Token, ESearchCase::IgnoreCase);
		if (Index == INDEX_NONE)
		{
			return FString();
		}
		Index += Token.Len();
		int32 End = Index;
		while (End < Params.Len() && !FChar::IsWhitespace(Params[End]))
		{
			++End;
		}
		return Params.Mid(Index, End - Index);
	}

	UObject* CreateAssetOfClass(const FString& PackagePath, const FString& AssetName, UClass* AssetClass, UFactory* Factory)
	{
		FAssetToolsModule& AssetToolsModule = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools");
		return AssetToolsModule.Get().CreateAsset(AssetName, PackagePath, AssetClass, Factory);
	}

	UBlueprint* CreateBlueprintAsset(const FString& PackagePath, const FString& AssetName, UClass* ParentClass)
	{
		const FString PackageName = FString::Printf(TEXT("%s/%s"), *PackagePath, *AssetName);
		UPackage* Package = CreatePackage(*PackageName);
		if (!Package)
		{
			return nullptr;
		}

		UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(
			ParentClass, Package, FName(*AssetName), BPTYPE_Normal,
			UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());

		if (Blueprint)
		{
			FAssetRegistryModule::AssetCreated(Blueprint);
			Package->MarkPackageDirty();
		}
		return Blueprint;
	}

	void SetObjectProperty(UObject* Object, const FName& PropertyName, UObject* Value)
	{
		if (!Object)
		{
			return;
		}
		if (FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(Object->GetClass(), PropertyName))
		{
			Property->SetObjectPropertyValue_InContainer(Object, Value);
			Object->Modify();
		}
		else
		{
			UE_LOG(LogFarboundSetup, Warning, TEXT("属性不存在：%s"), *PropertyName.ToString());
		}
	}

	UInputAction* CreateInputAction(const FString& PackagePath, const FString& AssetName, bool bAxis2D)
	{
		UInputAction_Factory* Factory = NewObject<UInputAction_Factory>();
		UInputAction* Action = Cast<UInputAction>(CreateAssetOfClass(PackagePath, AssetName, UInputAction::StaticClass(), Factory));
		if (Action)
		{
			Action->ValueType = bAxis2D ? EInputActionValueType::Axis2D : EInputActionValueType::Boolean;
			Action->MarkPackageDirty();
			UEditorAssetLibrary::SaveLoadedAsset(Action, false);
		}
		return Action;
	}

	void AddMapping(UInputMappingContext* Context, const UInputAction* Action, const FKey& Key, bool bSwizzleToY, bool bNegateX, bool bNegateY)
	{
		if (!Context || !Action)
		{
			return;
		}

		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);

		if (bSwizzleToY)
		{
			UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(Context);
			Swizzle->Order = EInputAxisSwizzle::YXZ;
			Mapping.Modifiers.Add(Swizzle);
		}

		if (bNegateX || bNegateY)
		{
			UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(Context);
			Negate->bX = bNegateX;
			Negate->bY = bNegateY;
			Negate->bZ = false;
			Mapping.Modifiers.Add(Negate);
		}
	}
}

int32 UFarboundSetupCommandlet::Main(const FString& Params)
{
	const FString Action = GetParamValue(Params, TEXT("action"));

	// ---------------- 清理 ----------------
	if (Action.Equals(TEXT("cleanup"), ESearchCase::IgnoreCase))
	{
		// 保留 /Game/Characters/Mannequins/Meshes（官方第三人称模板的骨骼网格）
		const FString KeepPrefix = TEXT("/Game/Characters/Mannequins/Meshes");

		const TArray<FString> TemplateAssets = UEditorAssetLibrary::ListAssets(TEXT("/Game/Characters/Mannequins"), true, false);
		for (const FString& AssetPath : TemplateAssets)
		{
			if (!AssetPath.StartsWith(KeepPrefix))
			{
				UEditorAssetLibrary::DeleteAsset(AssetPath);
			}
		}

		for (const TCHAR* Folder : { TEXT("/Game/Input"), TEXT("/Game/LevelPrototyping"), TEXT("/Game/ThirdPerson"),
			TEXT("/Game/__ExternalActors__/ThirdPerson"), TEXT("/Game/__ExternalObjects__/ThirdPerson") })
		{
			UEditorAssetLibrary::DeleteDirectory(Folder);
		}

		// 删除测试用的 GM / Character
		UEditorAssetLibrary::DeleteAsset(TEXT("/Game/Characters/GM_Main"));
		UEditorAssetLibrary::DeleteAsset(TEXT("/Game/Characters/BP_Character"));

		UE_LOG(LogFarboundSetup, Display, TEXT("清理完成"));
		return 0;
	}

	// ---------------- 创建 ----------------
	if (Action.Equals(TEXT("create"), ESearchCase::IgnoreCase))
	{
		const FString Root = TEXT("/Game/FARBOUND");
		const FString CharacterPath = Root / TEXT("Characters");
		const FString PlayerPath = Root / TEXT("Player");
		const FString GamePath = Root / TEXT("Game");
		const FString InputPath = Root / TEXT("Input");

		// 蓝图：角色 / 控制器+玩家状态 / 游戏模式+游戏状态
		UBlueprint* CharacterBP = CreateBlueprintAsset(CharacterPath, TEXT("BP_FarboundCharacter"), AFarboundCharacter::StaticClass());
		UBlueprint* ControllerBP = CreateBlueprintAsset(PlayerPath, TEXT("BP_FarboundPlayerController"), AFarboundPlayerController::StaticClass());
		UBlueprint* PlayerStateBP = CreateBlueprintAsset(PlayerPath, TEXT("BP_FarboundPlayerState"), AFarboundPlayerState::StaticClass());
		UBlueprint* GameModeBP = CreateBlueprintAsset(GamePath, TEXT("BP_FarboundGameMode"), AFarboundGameMode::StaticClass());
		UBlueprint* GameStateBP = CreateBlueprintAsset(GamePath, TEXT("BP_FarboundGameState"), AFarboundGameState::StaticClass());

		// 输入资产
		UInputAction* MoveAction = CreateInputAction(InputPath, TEXT("IA_Move"), true);
		UInputAction* LookAction = CreateInputAction(InputPath, TEXT("IA_Look"), true);
		UInputAction* JumpAction = CreateInputAction(InputPath, TEXT("IA_Jump"), false);
		UInputAction* Weapon1 = CreateInputAction(InputPath, TEXT("IA_Weapon1"), false);
		UInputAction* Weapon2 = CreateInputAction(InputPath, TEXT("IA_Weapon2"), false);
		UInputAction* Weapon3 = CreateInputAction(InputPath, TEXT("IA_Weapon3"), false);
		UInputAction* Weapon4 = CreateInputAction(InputPath, TEXT("IA_Weapon4"), false);

		UInputMappingContext_Factory* ImcFactory = NewObject<UInputMappingContext_Factory>();
		UInputMappingContext* IMC = Cast<UInputMappingContext>(CreateAssetOfClass(InputPath, TEXT("IMC_Default"), UInputMappingContext::StaticClass(), ImcFactory));

		if (IMC)
		{
			AddMapping(IMC, MoveAction, EKeys::W, true, false, false);
			AddMapping(IMC, MoveAction, EKeys::S, true, false, true);
			AddMapping(IMC, MoveAction, EKeys::D, false, false, false);
			AddMapping(IMC, MoveAction, EKeys::A, false, true, false);

			AddMapping(IMC, LookAction, EKeys::Mouse2D, false, false, true);

			AddMapping(IMC, JumpAction, EKeys::SpaceBar, false, false, false);
			AddMapping(IMC, Weapon1, EKeys::One, false, false, false);
			AddMapping(IMC, Weapon2, EKeys::Two, false, false, false);
			AddMapping(IMC, Weapon3, EKeys::Three, false, false, false);
			AddMapping(IMC, Weapon4, EKeys::Four, false, false, false);

			IMC->MarkPackageDirty();
			UEditorAssetLibrary::SaveLoadedAsset(IMC, false);
			UE_LOG(LogFarboundSetup, Display, TEXT("IMC_Default 映射数：%d"), IMC->GetMappings().Num());
		}

		// 角色蓝图赋初值
		if (CharacterBP && CharacterBP->GeneratedClass)
		{
			UObject* CDO = CharacterBP->GeneratedClass->GetDefaultObject();
			SetObjectProperty(CDO, TEXT("DefaultMappingContext"), IMC);
			SetObjectProperty(CDO, TEXT("MoveAction"), MoveAction);
			SetObjectProperty(CDO, TEXT("LookAction"), LookAction);
			SetObjectProperty(CDO, TEXT("JumpAction"), JumpAction);
			SetObjectProperty(CDO, TEXT("Weapon1Action"), Weapon1);
			SetObjectProperty(CDO, TEXT("Weapon2Action"), Weapon2);
			SetObjectProperty(CDO, TEXT("Weapon3Action"), Weapon3);
			SetObjectProperty(CDO, TEXT("Weapon4Action"), Weapon4);
			CharacterBP->MarkPackageDirty();
			UEditorAssetLibrary::SaveLoadedAsset(CharacterBP, false);
		}

		// 游戏模式蓝图赋初值
		if (GameModeBP && GameModeBP->GeneratedClass)
		{
			UObject* CDO = GameModeBP->GeneratedClass->GetDefaultObject();
			SetObjectProperty(CDO, TEXT("DefaultPawnClass"), CharacterBP ? CharacterBP->GeneratedClass : nullptr);
			SetObjectProperty(CDO, TEXT("PlayerControllerClass"), ControllerBP ? ControllerBP->GeneratedClass : nullptr);
			SetObjectProperty(CDO, TEXT("PlayerStateClass"), PlayerStateBP ? PlayerStateBP->GeneratedClass : nullptr);
			SetObjectProperty(CDO, TEXT("GameStateClass"), GameStateBP ? GameStateBP->GeneratedClass : nullptr);
			GameModeBP->MarkPackageDirty();
			UEditorAssetLibrary::SaveLoadedAsset(GameModeBP, false);
		}

		for (UBlueprint* BP : { CharacterBP, ControllerBP, PlayerStateBP, GameModeBP, GameStateBP })
		{
			if (BP)
			{
				FKismetEditorUtilities::CompileBlueprint(BP);
				UEditorAssetLibrary::SaveLoadedAsset(BP, false);
			}
		}

		UE_LOG(LogFarboundSetup, Display, TEXT("资产创建完成"));
		return 0;
	}

	UE_LOG(LogFarboundSetup, Error, TEXT("未知 -action：%s（支持 cleanup / create）"), *Action);
	return 1;
}
