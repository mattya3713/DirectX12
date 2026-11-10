#include "99_Utility/Debug/Imgui/BTTreeEditor.h"

int main()
{
	// 登録元やエディタの破棄後もアクションを実行できる.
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
	// 循環や重複があるツリーを実行する.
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

	// 不正なツリーへの編集は元のデータを保持する.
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
	BTTreeModel full{};
	full.RootId = full.AddNode("Decorator", "root");
	const std::string full_child{ full.AddNode("Action", "child") };
	if (!full.Attach(full.RootId, full_child)) { return 15; }
	const auto full_before{ full.ToJson() };
	if (!full.DuplicateSubtree(full_child).empty() || full.ToJson() != full_before) { return 16; }

	// ノードIDが元のツリー内にある場合も安全に複製する.
	BTTreeModel alias{};
	alias.RootId = alias.AddNode("Selector", "root");
	const std::string alias_child{ alias.AddNode("Action", "child") };
	if (!alias.Attach(alias.RootId, alias_child)) { return 17; }
	alias.Nodes.shrink_to_fit();
	const std::string copy_id{ alias.DuplicateSubtree(alias.Nodes[1].Id) };
	if (copy_id.empty() || !alias.Find(copy_id) || alias.FindParentId(copy_id) != alias.RootId) { return 18; }
	if (!alias.IsConnected()) { return 19; }
	// 子を別の親へ移す.
	BTTreeModel reparent{};
	const std::string source{ reparent.AddNode("Selector", "source") };
	const std::string destination{ reparent.AddNode("Selector", "destination") };
	const std::string first{ reparent.AddNode("Action", "first") };
	const std::string second{ reparent.AddNode("Action", "second") };
	if (!reparent.Attach(source, first) || !reparent.Attach(source, second)) { return 20; }
	if (!reparent.Attach(destination, reparent.Find(source)->Children[0])) { return 21; }
	if (reparent.Find(source)->Children != std::vector<std::string>{ second } ||
		reparent.Find(destination)->Children != std::vector<std::string>{ first }) { return 22; }
	// 読み込み失敗時は元のツリーを保持する.
	BTTreeModel parsing{};
	parsing.RootId = parsing.AddNode("Action", "keep");
	const auto parsing_before{ parsing.ToJson() };
	try {
		parsing.FromJson({ { "root", "new" }, { "nodes", {{{ "id", "new" }, { "type", 42 }}} } });
		return 23;
	}
	catch (const nlohmann::json::exception&) {}
	if (parsing.ToJson() != parsing_before) { return 24; }
	parsing.FromJson({ { "root", "empty" } });
	if (parsing.RootId != "empty" || !parsing.Nodes.empty()) { return 25; }
	BTTreeModel repeated{};
	repeated.RootId = repeated.AddNode("Sequence", "root");
	const std::string repeat_child{ repeated.AddNode("Action", "child") };
	repeated.Find(repeated.RootId)->Children = { repeat_child, repeat_child };
	const std::string repeat_error{ BTValidateModel(repeated) };
	if (repeat_error.find("重複または循環") == std::string::npos) { return 26; }
	return 0;
}
