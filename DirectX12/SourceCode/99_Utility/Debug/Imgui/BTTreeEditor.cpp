#include "BTTreeEditor.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <string>
#include <utility>

#include "ImGuiManager.h"
#include "99_Utility/BehaviorTree/ActionNode.h"
#include "99_Utility/BehaviorTree/CompositeNodeBase.h"
#include "99_Utility/BehaviorTree/DecoratorNode.h"
#include "99_Utility/BehaviorTree/NodeStatus.h"
#include "99_Utility/BehaviorTree/SelectorNode.h"
#include "99_Utility/BehaviorTree/SequenceNode.h"
#include "99_Utility/FileManager/FileManager.h"

namespace {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : Behavior Tree編集の取り消しと再実行.
	* @pattern   : Command.
	**********************************************************************************/
	class BTModelCommand final : public IEditorCommand
	{
	public:
		/**********************************************************
		* @brief     : 編集履歴を初期化する.
		* @param[in] : pOwner   編集対象.
		* @param[in] : OldModel 編集前のモデル.
		* @param[in] : NewModel 編集後のモデル.
		* @param[in] : pLabel   履歴より長く保持される操作名.
		**********************************************************/
		BTModelCommand(BTTreeEditor* pOwner, BTTreeModel OldModel, BTTreeModel NewModel, const char* pLabel)
			: m_pOwner   { pOwner }
			, m_OldModel { std::move(OldModel) }
			, m_NewModel { std::move(NewModel) }
			, m_Label    { pLabel }
		{
		}

		void Execute() override { m_pOwner->ApplyModel(m_NewModel); }
		void Undo() override { m_pOwner->ApplyModel(m_OldModel); }
		const char* GetLabel() const override { return m_Label; }

	private:
		BTTreeEditor* const m_pOwner;   // 編集対象.
		const BTTreeModel   m_OldModel; // 編集前のモデル.
		const BTTreeModel   m_NewModel; // 編集後のモデル.
		const char* const   m_Label;    // 履歴より長く保持される操作名.
	};

	/**********************************************************
	* @brief      : JSONファイルを読み込む.
	* @param[in]  : FilePath 読み込み先.
	* @param[out] : OutData  読み込んだJSON.
	* @return     : bool     読み込めた場合はtrue.
	**********************************************************/
	bool TryReadJson(const std::filesystem::path& FilePath, nlohmann::json& OutData)
	{
		std::ifstream file{ FilePath };
		if (!file) { return false; }
		nlohmann::json data = nlohmann::json::parse(file, nullptr, false);
		if (data.is_discarded() || data.empty()) { return false; }
		OutData = std::move(data);
		return true;
	}

	/**********************************************************
	* @brief      : JSONから編集データを読み込む.
	* @param[in]  : Data     読み込むJSON.
	* @param[out] : OutModel 読み込んだデータ.
	* @return     : bool     読み込めた場合はtrue.
	**********************************************************/
	bool TryReadModel(const nlohmann::json& Data, BTTreeModel& OutModel)
	{
		if (!Data.is_object()) { return false; }
		BTTreeModel loaded{};
		try { loaded.FromJson(Data); }
		catch (const nlohmann::json::exception&) { return false; }
		OutModel = std::move(loaded);
		return true;
	}

	// 子追加UI用の種別一覧.
	constexpr const char* NODE_TYPES[] = { "Selector", "Sequence", "Decorator", "Action" };
	const char* const NODE_TYPE_LABELS[] = {
		IMGUI_JP("選択"), IMGUI_JP("順次実行"), IMGUI_JP("条件・結果の変換"), IMGUI_JP("行動")
	};
	static_assert(std::size(NODE_TYPES) == std::size(NODE_TYPE_LABELS));

	// 保存する種別キーから表示名を引く.
	const char* NodeTypeLabel(const std::string& Type) noexcept
	{
		for (size_t i = 0; i < std::size(NODE_TYPES); ++i) {
			if (Type == NODE_TYPES[i]) { return NODE_TYPE_LABELS[i]; }
		}
		return Type.c_str();
	}

} // namespace

BTTreeEditor::BTTreeEditor()
	: m_Model{}
	, m_Commands{}
	, m_SelectedId{}
	, m_SaveStatus{}
	, m_FilePath{ DEFAULT_FILE }
	, m_NewNodeType{ 0 }
#if _DEBUG
	, m_spLastActiveAction{ std::make_shared<std::string>() }
#endif
{
	// 空の状態から始める(読込ボタンまたは子追加で構築する).
}

// 編集画面を描画する.
void BTTreeEditor::Draw()
{
	ImGui::SetNextWindowPos(ImVec2(860.0f, 430.0f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(420.0f, 380.0f), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin(IMGUI_JP("行動ツリーエディター###Behavior Tree Editor"))) { ImGui::End(); return; }

	// Ctrl+Z / Ctrl+Y(Ctrl+Shift+Z).
	m_Commands.HandleShortcuts();

	// ---- ファイル操作 ----
	if (ImGui::Button(IMGUI_JP("保存")))
	{
		m_SaveStatus = FileManager::JsonSave(m_FilePath, m_Model.ToJson())
			? std::string(IMGUI_JP("保存しました: ")) + m_FilePath
			: std::string(IMGUI_JP("保存に失敗しました"));
	}
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("読込")))
	{
		nlohmann::json data{};
		if (TryReadJson(m_FilePath, data))
		{
			BTTreeModel loaded{};
			if (TryReadModel(data, loaded)) {
				Mutate("JSON読込", [&loaded](BTTreeModel& model) { model = std::move(loaded); });
				m_SaveStatus = std::string(IMGUI_JP("読み込みました: ")) + m_FilePath;
			}
			else { m_SaveStatus = IMGUI_JP("データの形式が不正です"); }
		}
		else
		{
			m_SaveStatus = std::string(IMGUI_JP("ファイルを読み込めません: ")) + m_FilePath;
		}
	}
	ImGui::SameLine();

	// 履歴状況の表示(Ctrl+Z / Ctrl+Yの案内を兼ねる).
	{
		ImGui::Text(IMGUI_JP("元に戻す: %d / やり直す: %d"),
			static_cast<int>(m_Commands.GetUndoDepth()), static_cast<int>(m_Commands.GetRedoDepth()));
	}

	if (!m_SaveStatus.empty())
	{
		ImGuiManager::Text(m_SaveStatus.c_str());
	}

	ImGui::Separator();

	// ---- ツリー階層 ----
	if (m_Model.RootId.empty())
	{
		if (ImGui::Button(IMGUI_JP("ルートノードを作成（選択）")))
		{
			Mutate("根ノード作成", [](BTTreeModel& model) {
				model.RootId = model.AddNode("Selector", "root");
			});
		}
	}
	else
	{
		std::vector<std::string_view> path{};
		DrawNodeTree(m_Model.RootId, 0, path);
	}

	DrawSelectedPanel();

#if _DEBUG
	if (!m_spLastActiveAction->empty())
	{
		ImGui::Separator();
		ImGui::Text(IMGUI_JP("直近に実行した行動: %s"), m_spLastActiveAction->c_str());
	}
#endif

	ImGui::End();
}

// 実行用のツリーを構築する.
std::unique_ptr<RootNode> BTTreeEditor::BuildRuntime(const ActionRegistry& Actions)
{
	// 再帰構築ヘルパ(モデルID→ランタイムノード).
	std::vector<std::string> path{};
	std::function<std::unique_ptr<NodeBase>(const std::string&)> build = [&](const std::string& id) -> std::unique_ptr<NodeBase>
	{
		const BTNodeDesc* p_desc = m_Model.Find(id);
		if (!p_desc || std::find(path.begin(), path.end(), id) != path.end()) { return nullptr; }

		// 現在の経路だけを追跡し、循環した枝を除く.
		path.push_back(id);
		struct PathGuard final {
			std::vector<std::string>& Path;
			~PathGuard() { Path.pop_back(); }
		} guard{ path };

		if (p_desc->Type == "Selector")
		{
			auto up_selector{ std::make_unique<SelectorNode>() };
			for (const std::string& child : p_desc->Children)
			{
				if (auto up_child = build(child)) { up_selector->AdoptChild(std::move(up_child)); }
			}
			return up_selector;
		}

		if (p_desc->Type == "Sequence")
		{
			auto up_sequence{ std::make_unique<SequenceNode>() };
			for (const std::string& child : p_desc->Children)
			{
				if (auto up_child = build(child)) { up_sequence->AdoptChild(std::move(up_child)); }
			}
			return up_sequence;
		}

		if (p_desc->Type == "Decorator")
		{
			auto up_decorator = std::make_unique<DecoratorNode>(
				static_cast<DecoratorNode::Mode>(p_desc->DecoratorMode), p_desc->MaxRetry);
			for (const std::string& child : p_desc->Children)
			{
				if (auto up_child = build(child))
				{
					up_decorator->SetChild(std::move(up_child));
					break; // 子は1件まで.
				}
			}
			return up_decorator;
		}

		if (p_desc->Type == "Action")
		{
#if _DEBUG
			// 実行中ノード表示のため、Action実行時に名前を記録してからレジストリ処理へ委譲する.
			const std::string action_name = p_desc->Name;
			const auto it = Actions.find(action_name);
			std::function<NodeStatus()> action = (it != Actions.end())
				? it->second
				: []() { return NodeStatus::Failure; };
			std::function<NodeStatus()> wrapped = [state = m_spLastActiveAction, action_name, action = std::move(action)]() -> NodeStatus {
				*state = action_name;
				return action();
			};
			return std::make_unique<ActionNode>(std::move(wrapped));
#else
			const auto it = Actions.find(p_desc->Name);
			std::function<NodeStatus()> func = (it != Actions.end())
				? it->second
				: []() { return NodeStatus::Failure; };
			return std::make_unique<ActionNode>(std::move(func));
#endif
		}

		return nullptr;
	};

	std::unique_ptr<RootNode> p_root = std::make_unique<RootNode>();
	if (auto up_child = build(m_Model.RootId))
	{
		p_root->SetChild(std::move(up_child));
	}

	return p_root;
}

// 編集データを一括差し替える.
void BTTreeEditor::ApplyModel(const BTTreeModel& Model)
{
	// 反映前にコピーを用意する.
	if (&Model != &m_Model)
	{
		BTTreeModel candidate{ Model };
		m_Model = std::move(candidate);
	}

	// 選択中ノードが消えていたら選択解除.
	if (!m_SelectedId.empty() && !m_Model.Find(m_SelectedId))
	{
		m_SelectedId.clear();
	}
}

// ツリー階層を描画する.
void BTTreeEditor::DrawNodeTree(const std::string& Id, int Depth, std::vector<std::string_view>& Path)
{
	if (std::find(Path.begin(), Path.end(), Id) != Path.end()) {
		ImGui::TextUnformatted(IMGUI_JP("循環参照のため表示を中断しました"));
		return;
	}

	const BTNodeDesc* p_node = m_Model.Find(Id);
	if (!p_node) { return; }

	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
	if (p_node->Children.empty()) { flags |= ImGuiTreeNodeFlags_Leaf; }
	if (Id == m_SelectedId) { flags |= ImGuiTreeNodeFlags_Selected; }

	ImGui::SetNextItemOpen(Depth == 0, ImGuiCond_FirstUseEver);
	const bool opened = ImGui::TreeNodeEx(Id.c_str(), flags, "%s[%s] %s",
		NodeTypeLabel(p_node->Type), p_node->Id.c_str(), p_node->Name.c_str());

	if (ImGui::IsItemClicked())
	{
		m_SelectedId = Id;
	}

	if (opened)
	{
		Path.push_back(Id);
		for (const std::string& child : p_node->Children)
		{
			DrawNodeTree(child, Depth + 1, Path);
		}
		Path.pop_back();
		ImGui::TreePop();
	}
}

// 選択中ノードの操作を描画する.
void BTTreeEditor::DrawSelectedPanel()
{
	const BTNodeDesc* p_selected = m_Model.Find(m_SelectedId);

	ImGui::Separator();

	if (!p_selected)
	{
		ImGui::TextUnformatted(IMGUI_JP("ノードを選択すると編集できます"));
		return;
	}

	char name_buf[64] = {};
	strncpy_s(name_buf, p_selected->Name.c_str(), sizeof(name_buf) - 1);
	if (ImGui::InputText(IMGUI_JP("名前"), name_buf, sizeof(name_buf)))
	{
		const std::string new_name = name_buf;
		Mutate("名前変更", [&SelectedId = m_SelectedId, new_name](BTTreeModel& model) {
			if (BTNodeDesc* p_node = model.Find(SelectedId)) { p_node->Name = new_name; }
		});
		p_selected = m_Model.Find(m_SelectedId);
		if (!p_selected) { return; }
	}

	// Decorator専用プロパティ.
	if (p_selected->Type == "Decorator")
	{
		const char* mode_labels[] = { IMGUI_JP("反転"), IMGUI_JP("必ず成功"), IMGUI_JP("リトライ") };
		int mode = p_selected->DecoratorMode;
		if (ImGui::Combo(IMGUI_JP("変換ルール"), &mode, mode_labels, 3) && mode != p_selected->DecoratorMode)
		{
			Mutate("変換ルール変更", [&SelectedId = m_SelectedId, mode](BTTreeModel& model) {
				if (BTNodeDesc* p_node = model.Find(SelectedId)) { p_node->DecoratorMode = mode; }
			});
			p_selected = m_Model.Find(m_SelectedId);
			if (!p_selected) { return; }
		}

		int retry = static_cast<int>(p_selected->MaxRetry);
		if (ImGui::InputInt(IMGUI_JP("最大リトライ"), &retry))
		{
			retry = std::clamp(retry, 1, 99);
			if (retry != static_cast<int>(p_selected->MaxRetry))
			{
				Mutate("リトライ回数変更", [&SelectedId = m_SelectedId, retry](BTTreeModel& model) {
					if (BTNodeDesc* p_node = model.Find(SelectedId)) { p_node->MaxRetry = static_cast<std::uint32_t>(retry); }
				});
				p_selected = m_Model.Find(m_SelectedId);
				if (!p_selected) { return; }
			}
		}
	}

	ImGui::Spacing();

	// 子追加(Composite/Decorator/Rootのみ. Actionは子を持てない).
	const int max_children = BTMaxChildren(p_selected->Type);
	if (static_cast<int>(p_selected->Children.size()) < max_children)
	{
		ImGui::SetNextItemWidth(120.0f);
		ImGui::Combo("##newtype", &m_NewNodeType, NODE_TYPE_LABELS, static_cast<int>(std::size(NODE_TYPE_LABELS)));
		ImGui::SameLine();
		if (ImGui::Button(IMGUI_JP("子ノード追加")))
		{
			const std::string type = NODE_TYPES[m_NewNodeType];
			const std::string parent = m_SelectedId;
			Mutate("子ノード追加", [parent, type](BTTreeModel& model) {
				const std::string child_id = model.AddNode(type, "");
				model.Attach(parent, child_id);
			});

			// 追加した末尾ノードを選択しておく(連続作成しやすい).
			if (!m_Model.Nodes.empty()) { m_SelectedId = m_Model.Nodes.back().Id; }
		}
	}

	if (ImGui::Button(IMGUI_JP("複製")))
	{
		const std::string target = m_SelectedId;
		Mutate("部分木複製", [target](BTTreeModel& model) {
			model.DuplicateSubtree(target);
		});
	}

	ImGui::SameLine();
	if (m_SelectedId != m_Model.RootId && ImGui::Button(IMGUI_JP("削除")))
	{
		const std::string target = m_SelectedId;
		Mutate("部分木削除", [target](BTTreeModel& model) {
			model.DeleteSubtree(target);
		});
	}
}

// 編集操作を履歴に記録する.
void BTTreeEditor::Mutate(const char* pLabel, const std::function<void(BTTreeModel&)>& Operation)
{
	// 操作はコピーに適用し、履歴を確保してから本体へ反映する.
	BTTreeModel next{ m_Model };
	Operation(next);

	// 変化がなければ履歴に積まない.
	const bool changed = !(next.Nodes == m_Model.Nodes && next.RootId == m_Model.RootId);
	if (changed)
	{
		auto p_command = std::make_unique<BTModelCommand>(this, m_Model, std::move(next), pLabel);
		m_Commands.Execute(std::move(p_command));
	}
}
