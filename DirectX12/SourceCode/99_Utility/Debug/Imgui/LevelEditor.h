#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "00_Game/00_Scene/Level/LevelData.h"
#include "00_Game/00_Scene/Level/LevelLint.h"
#include "00_Game/50_Enemy/Definition/EnemyDefinitionCatalog.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : レベルシーンエディター(v1). .mstc静的オブジェクトの配置
*            : (位置・回転・スケール)、敵スポーン(定義ID+Transform)、
*            : Player/Bossスポーン地点を編集し、Data\Json\Level配下のJSONへ
*            : 保存/読込するImGuiツール. 保存・読込時にOnLevelChangedコールバック
*            : を飛ばすため、MainSceneはそれを受けてレベルを再構築できる.
*            : 当たり判定・地形高低差は対象外(見た目の配置のみ).
*            : 敵スポーンはデータ契約のみ(実体生成はEnemyFactory側タスク).
**********************************************************************************/

class LevelEditor final
{
public:
	enum class eSelectedType
	{
		None,
		Object,
		Primitive,
		EnemySpawn,
		PlayerSpawn,
		BossSpawn,
	};

	// 移動ギズモの軸(X=赤・Y=緑・Z=青).
	enum class eGizmoAxis
	{
		None,
		X,
		Y,
		Z,
	};

	LevelEditor();
	~LevelEditor() = default;

	// 毎フレーム呼ぶ. ファイル選択・オブジェクト編集・保存/読込を行う. m_bOpenがfalseの間は即returnする.
	void Draw();

	// 表示状態への参照(Debug Windowsパネルのチェックボックスから直接束縛する).
	bool& OpenRef() noexcept { return m_bOpen; }

	// 保存・読込でレベルJSONが確定するたびに呼ばれるコールバックを設定する.
	void SetOnLevelChanged(std::function<void(const std::filesystem::path&)> Callback);

	// Fキー等でカメラフォーカスが要求されたときに呼ばれるコールバックを設定する.
	void SetOnFocusRequested(std::function<void(const DirectX::XMFLOAT3&)> Callback);

	// 現在編集中のレベルJSONパス.
	const std::filesystem::path& GetCurrentPath() const noexcept { return m_SelectedPath; }

	// レベルJSONを読み込む(ファイルが無い・空の場合は空のLevelDescを返す).
	static LevelDesc LoadLevelJson(const std::filesystem::path& Path);

private:
	// Data\Json\Level配下の*.jsonを走査して選択肢を作る.
	void ScanFiles();

	// 選択中のJSONを読み込み、編集データへ反映する.
	void LoadSelected();

	// 編集内容を選択中(または新規名)のJSONへ書き戻す.
	bool SaveSelected();

	// Data\Model\mmdl\mstc配下の*.mstcを走査して選択肢を作る.
	void ScanMstcFiles();

	// 敵定義カタログ(JSON)を読み込み、選択肢のID一覧を更新する.
	void ScanEnemyDefinitions();

	// 現在のレベルJSONを検証し、結果パネル用のレポートを更新する.
	void RunLint();

	// 選択中オブジェクトのPositionへのポインタ(未選択・範囲外ならnullptr).
	DirectX::XMFLOAT3* GetSelectedPosition();

	// 選択中アイテムを削除する(未選択・範囲外なら何もしない).
	void DeleteSelected();

	// 選択中アイテムを直後に複製する(未選択・範囲外なら何もしない).
	void DuplicateSelected();

	// 移動ギズモのヒットテスト・ドラッグ・描画登録(毎フレームDraw()の先頭で呼ぶ).
	void UpdateGizmo();

	// Hierarchy側ウィンドウ(ファイル選択・一覧・追加・検証)を描画する.
	void DrawHierarchyPanel();

	// Inspector側ウィンドウ(選択中アイテムの編集)を描画する.
	void DrawInspectorPanel();

private:
	static constexpr const char* kJsonDir  = "Data\\Json\\Level";
	static constexpr const char* kMstcDir  = "Data\\Model\\mmdl\\mstc";

	std::vector<std::string>    m_FileNames;         // 選択肢(レベルJSONファイル名).
	std::string                 m_SelectedFile;      // 現在選択中のレベルJSONファイル名.
	std::filesystem::path       m_SelectedPath;      // 現在選択中のレベルJSONフルパス.

	std::vector<std::string>    m_MstcFileNames;     // 配置候補の.mstcファイル名.
	std::vector<std::string>    m_CatalogIds;        // 敵定義カタログのID一覧(コンボ候補).

	std::vector<LevelObjectDesc>      m_Objects;          // 編集中の配置オブジェクト.
	std::vector<LevelEnemySpawnDesc>  m_EnemySpawns;      // 編集中の敵スポーン.
	std::vector<LevelPrimitiveDesc>   m_Primitives;       // 編集中のプリミティブ.
	LevelSpawnDesc                    m_PlayerSpawn;      // Player初期位置.
	LevelSpawnDesc                    m_BossSpawn;        // Boss初期位置.
	eSelectedType                     m_SelectedType = eSelectedType::None; // ヒエラルキーで選択中の種類.
	size_t                            m_SelectedIndex = 0; // 配列要素の選択インデックス.

	eGizmoAxis                        m_HoverAxis = eGizmoAxis::None; // カーソル直下の軸(許容ピクセル内で最も近いもの).
	eGizmoAxis                        m_DragAxis = eGizmoAxis::None; // ドラッグ固定中の軸(解放までホバーに追従しない).
	DirectX::XMFLOAT3                 m_DragStartPosition = { 0.0f, 0.0f, 0.0f }; // ドラッグ開始時のオブジェクト位置.
	float                             m_DragStartAxisT = 0.0f; // ドラッグ開始時の軸上パラメータ(差分移動の基準).

	EnemyDefinitionCatalog            m_Catalog;          // 敵IDのコンボ候補・未知ID検証用.

	char m_NewFileName[128] = {};                    // 新規保存用のファイル名入力バッファ.

	bool             m_LintRan   = false; // 検証を1度でも実行したか(未実行時は「問題なし」を出さない).
	LevelLintReport  m_LintReport;        // 最新の検証結果(検証ボタン・保存/読込時に更新).

	std::function<void(const std::filesystem::path&)> m_OnLevelChanged; // レベル確定時のコールバック.
	std::function<void(const DirectX::XMFLOAT3&)> m_OnFocusRequested; // カメラフォーカス要求時のコールバック.

	bool m_IsSaveFailed; // 保存失敗の表示.

	bool m_bOpen = false; // 表示中か(既定は非表示. レベル編集時だけWindowメニューから開く運用にする).
};
