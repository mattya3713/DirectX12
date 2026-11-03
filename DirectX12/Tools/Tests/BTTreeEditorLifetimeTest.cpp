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

	BTNodeDesc action{};
	action.Id = "action";
	action.Type = "Action";
	action.Name = "run";
	cyclic.Nodes[0].Children.push_back(action.Id);
	cyclic.Nodes.push_back(action);
	editor.ApplyModel(cyclic);
	BTTreeEditor::ActionRegistry registry{};
	registry["run"] = [&calls]() { ++calls; return NodeStatus::Success; };
	root = editor.BuildRuntime(registry);
	if (!root || root->Tick() != NodeStatus::Success || calls != 3) { return 5; }

	cyclic.Nodes[0].Type = "Sequence";
	cyclic.Nodes[0].Children = { action.Id, action.Id };
	editor.ApplyModel(cyclic);
	root = editor.BuildRuntime(registry);
	if (!root || root->Tick() != NodeStatus::Success || calls != 5) { return 6; }

	BTTreeModel malformed{};
	BTNodeDesc parent{};
	parent.Id = "root";
	parent.Type = "Sequence";
	parent.Children = { "loop" };
	BTNodeDesc loop{};
	loop.Id = "loop";
	loop.Type = "Sequence";
	loop.Children = { "loop" };
	malformed.RootId = parent.Id;
	malformed.Nodes = { parent, loop };
	const auto before{ malformed.ToJson() };
	if (malformed.Attach("root", "loop")) { return 7; }
	if (malformed.DeleteSubtree("loop")) { return 8; }
	if (!malformed.DuplicateSubtree("loop").empty()) { return 9; }
	if (malformed.ToJson() != before) { return 10; }

	loop.Children = { "missing" };
	malformed.Nodes = { parent, loop };
	const auto missing_before{ malformed.ToJson() };
	if (malformed.Attach("root", "loop")) { return 11; }
	if (malformed.DeleteSubtree("loop")) { return 12; }
	if (!malformed.DuplicateSubtree("loop").empty()) { return 13; }
	if (malformed.ToJson() != missing_before) { return 14; }
	return 0;
}
