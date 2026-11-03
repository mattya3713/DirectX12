#include "99_Utility/Debug/Imgui/BTTreeEditor.h"

int main()
{
	int calls{ 0 };
	std::unique_ptr<RootNode> root{};
	{
		BTTreeEditor editor{};
		BTTreeModel model{};
		BTNodeDesc node{};
		node.Id = "n";
		node.Type = "Action";
		node.Name = "run";
		model.Nodes.push_back(node);
		model.RootId = node.Id;
		editor.ApplyModel(model);
		{
			BTTreeEditor::ActionRegistry registry{};
			registry["run"] = [&calls]() { ++calls; return NodeStatus::Success; };
			root = editor.BuildRuntime(registry);
		}
		if (root->Tick() != NodeStatus::Success || calls != 1) { return 1; }
#if _DEBUG
		if (editor.GetLastActiveAction() != "run") { return 2; }
#endif
	}
	if (root->Tick() != NodeStatus::Success || calls != 2) { return 3; }
	BTTreeEditor editor{};
	BTTreeModel cyclic{};
	BTNodeDesc selector{};
	selector.Id = "cycle";
	selector.Type = "Selector";
	selector.Children.push_back(selector.Id);
	cyclic.Nodes.push_back(selector);
	cyclic.RootId = selector.Id;
	editor.ApplyModel(cyclic);
	root = editor.BuildRuntime({});
	if (!root || root->Tick() != NodeStatus::Failure) { return 4; }
	return 0;
}