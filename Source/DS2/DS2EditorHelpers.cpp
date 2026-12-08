#include "DS2EditorHelpers.h"

#if WITH_EDITOR
#include "EdGraph/EdGraph.h"
#include "Engine/Blueprint.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"

bool UDS2EditorHelpers::ResetAndReparentBlueprint(UBlueprint* Blueprint, UClass* NewParentClass)
{
	if (!Blueprint || !NewParentClass)
	{
		return false;
	}

	Blueprint->Modify();

	for (UEdGraph* Graph : Blueprint->UbergraphPages)
	{
		if (Graph)
		{
			TArray<UEdGraphNode*> NodesCopy = Graph->Nodes;
			for (UEdGraphNode* Node : NodesCopy)
			{
				if (Node)
				{
					FBlueprintEditorUtils::RemoveNode(Blueprint, Node, true);
				}
			}
		}
	}

	TArray<UEdGraph*> FuncGraphsCopy = Blueprint->FunctionGraphs;
	for (UEdGraph* FuncGraph : FuncGraphsCopy)
	{
		if (FuncGraph)
		{
			FBlueprintEditorUtils::RemoveGraph(Blueprint, FuncGraph);
		}
	}

	Blueprint->ParentClass = NewParentClass;
	FBlueprintEditorUtils::RefreshAllNodes(Blueprint);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);

	return Blueprint->Status != BS_Error;
}
#endif
