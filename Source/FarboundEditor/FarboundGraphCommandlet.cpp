// 图工具命令集实现。

#include "FarboundGraphCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Editor.h"
#include "EditorAssetLibrary.h"
#include "Engine/Blueprint.h"
#include "K2Node_CallFunction.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogFarboundGraph, Log, All);

UFarboundGraphCommandlet::UFarboundGraphCommandlet()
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
		if (Params[Index] == TEXT('"'))
		{
			++Index;
			End = Params.Find(TEXT("\""), ESearchCase::IgnoreCase, ESearchDir::FromStart, Index);
			return End == INDEX_NONE ? Params.Mid(Index) : Params.Mid(Index, End - Index);
		}
		while (End < Params.Len() && !FChar::IsWhitespace(Params[End]))
		{
			++End;
		}
		return Params.Mid(Index, End - Index);
	}

	UEdGraphPin* FindExecPin(UEdGraphNode* Node, EEdGraphPinDirection Direction)
	{
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec && Pin->Direction == Direction)
			{
				return Pin;
			}
		}
		return nullptr;
	}
}

int32 UFarboundGraphCommandlet::Main(const FString& Params)
{
	const FString AssetPath = GetParamValue(Params, TEXT("path"));
	const FString Action = GetParamValue(Params, TEXT("action"));
	const FString NamesParam = GetParamValue(Params, TEXT("names"));

	if (AssetPath.IsEmpty())
	{
		UE_LOG(LogFarboundGraph, Error, TEXT("缺少 -path 参数"));
		return 1;
	}

	UBlueprint* Blueprint = LoadObject<UBlueprint>(nullptr, *AssetPath);
	if (!Blueprint)
	{
		UE_LOG(LogFarboundGraph, Error, TEXT("加载蓝图失败：%s"), *AssetPath);
		return 1;
	}

	TArray<UEdGraph*> Graphs;
	Blueprint->GetAllGraphs(Graphs);

	if (Action.Equals(TEXT("dump"), ESearchCase::IgnoreCase))
	{
		const FString OutputPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("GraphDump"), FString::Printf(TEXT("%s.txt"), *Blueprint->GetName()));
		FString Output;
		Output += FString::Printf(TEXT("Blueprint: %s\nGraphs: %d\n"), *AssetPath, Graphs.Num());

		for (UEdGraph* Graph : Graphs)
		{
			Output += FString::Printf(TEXT("\n=== Graph: %s ===\n"), *Graph->GetName());
			for (UEdGraphNode* Node : Graph->Nodes)
			{
				if (!Node)
				{
					continue;
				}
				Output += FString::Printf(TEXT("  [%s] %s\n"), *Node->GetClass()->GetName(), *Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString());

				for (UEdGraphPin* Pin : Node->Pins)
				{
					if (!Pin)
					{
						continue;
					}
					FString Links;
					for (UEdGraphPin* Linked : Pin->LinkedTo)
					{
						if (Linked && Linked->GetOwningNode())
						{
							Links += FString::Printf(TEXT("%s.%s;"), *Linked->GetOwningNode()->GetName(), *Linked->PinName.ToString());
						}
					}
					Output += FString::Printf(TEXT("      %s %s -> [%s]\n"),
						Pin->Direction == EGPD_Input ? TEXT("IN ") : TEXT("OUT"),
						*Pin->PinName.ToString(), *Links);
				}
			}
		}

		FFileHelper::SaveStringToFile(Output, *OutputPath);
		UE_LOG(LogFarboundGraph, Display, TEXT("已导出 %s"), *OutputPath);
		return 0;
	}

	if (Action.Equals(TEXT("bypass"), ESearchCase::IgnoreCase))
	{
		TArray<FString> Names;
		NamesParam.ParseIntoArray(Names, TEXT(","), true);

		int32 Bypassed = 0;
		for (UEdGraph* Graph : Graphs)
		{
			for (UEdGraphNode* Node : Graph->Nodes)
			{
				UK2Node_CallFunction* CallNode = Cast<UK2Node_CallFunction>(Node);
				if (!CallNode)
				{
					continue;
				}

				const FString FunctionName = CallNode->GetFunctionName().ToString();
				if (!Names.Contains(FunctionName))
				{
					continue;
				}

				UEdGraphPin* ExecIn = FindExecPin(CallNode, EGPD_Input);
				UEdGraphPin* ExecOut = FindExecPin(CallNode, EGPD_Output);
				UEdGraphPin* PrevOut = (ExecIn && ExecIn->LinkedTo.Num() > 0) ? ExecIn->LinkedTo[0] : nullptr;
				UEdGraphPin* NextIn = (ExecOut && ExecOut->LinkedTo.Num() > 0) ? ExecOut->LinkedTo[0] : nullptr;

				CallNode->BreakAllNodeLinks();

				if (PrevOut && NextIn)
				{
					PrevOut->MakeLinkTo(NextIn);
				}

				++Bypassed;
				UE_LOG(LogFarboundGraph, Display, TEXT("已断开调用节点：%s.%s"), *Graph->GetName(), *FunctionName);
			}
		}

		if (Bypassed > 0)
		{
			FKismetEditorUtilities::CompileBlueprint(Blueprint);
			Blueprint->GetOutermost()->MarkPackageDirty();
			UEditorAssetLibrary::SaveLoadedAsset(Blueprint, false);
			UE_LOG(LogFarboundGraph, Display, TEXT("共断开 %d 个节点，已保存并重新编译"), Bypassed);
		}
		else
		{
			UE_LOG(LogFarboundGraph, Warning, TEXT("没有找到匹配 %s 的调用节点"), *NamesParam);
		}
		return 0;
	}

	UE_LOG(LogFarboundGraph, Error, TEXT("未知 -action：%s（支持 dump / bypass）"), *Action);
	return 1;
}
