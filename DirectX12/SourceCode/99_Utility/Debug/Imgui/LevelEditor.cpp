#include "LevelEditor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

#include "00_Game/00_Scene/Level/LevelLint.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/50_Input/Input.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/20_Render/Debug/DebugColliderRenderer.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {

	constexpr const char* ENEMY_DEFINITION_JSON = "Data\\Json\\Enemy\\Definitions.json";

	/**********************************************************
	* @brief     : 指定の拡張子を持つ通常ファイルの名前を集める.
	* @param[in] : Directory 走査するディレクトリ.
	* @param[in] : Extension ドットを含む拡張子.
	* @return    : std::vector<std::string> 昇順のファイル名一覧.
	**********************************************************/
	std::vector<std::string> ScanFileNames(const std::filesystem::path& Directory, const char* Extension)
	{
		namespace fs = std::filesystem;

		std::vector<std::string> files{};
		std::error_code scan_error{};
		const fs::directory_iterator end{};
		for (fs::directory_iterator it{ Directory, scan_error }; !scan_error && it != end; it.increment(scan_error))
		{
			if (it->path().extension() != Extension) { continue; }

			// 項目を確認できない場合は、後続のファイルの走査を続ける.
			std::error_code entry_error{};
			if (it->is_regular_file(entry_error)) {
				files.push_back(it->path().filename().string());
			}
		}

		std::sort(files.begin(), files.end());
		return files;
	}

	// 基本形状の表示名を返す.
	const char* PrimitiveShapeName(ePrimitiveShape Shape)
	{
		switch (Shape)
		{
		case ePrimitiveShape::Plane: return IMGUI_JP("平面");
		case ePrimitiveShape::Sphere: return IMGUI_JP("球");
		case ePrimitiveShape::Cylinder: return IMGUI_JP("円柱");
		default: return IMGUI_JP("箱");
		}
	}

	/**********************************************************
	* @brief     : カタログに存在しない敵IDを数える.
	* @param[in] : Spawns  保存する敵の配置.
	* @param[in] : Catalog 敵定義の一覧.
	* @return    : 存在しないIDを持つ配置の数.
	**********************************************************/
	int CountUnknownEnemyIds(const std::vector<LevelEnemySpawnDesc>& Spawns, const EnemyDefinitionCatalog& Catalog)
	{
		int unknown = 0;
		for (const LevelEnemySpawnDesc& spawn : Spawns)
		{
			if (!Catalog.Contains(spawn.DefinitionId)) { ++unknown; }
		}
		return unknown;
	}

	constexpr float GIZMO_LENGTH = 2.5f; // 軸の長さ(ワールド単位. カメラ距離補正はしない).
	constexpr float GIZMO_HOVER_THRESHOLD_PX = 10.0f; // ホバー判定の許容距離.
	constexpr float GIZMO_ARROW_LENGTH = 0.3f; // 矢印先端の戻し長さ.
	constexpr float GIZMO_ARROW_WIDTH = 0.18f; // 矢印先端の開き幅.

	constexpr LevelEditor::eGizmoAxis GIZMO_AXES[] = {
		LevelEditor::eGizmoAxis::X, LevelEditor::eGizmoAxis::Y, LevelEditor::eGizmoAxis::Z,
	};

	// 軸方向ベクトルを返す.
	DirectX::XMFLOAT3 GizmoAxisDir(LevelEditor::eGizmoAxis Axis) noexcept
	{
		switch (Axis)
		{
		case LevelEditor::eGizmoAxis::X: return { 1.0f, 0.0f, 0.0f };
		case LevelEditor::eGizmoAxis::Y: return { 0.0f, 1.0f, 0.0f };
		default: return { 0.0f, 0.0f, 1.0f };
		}
	}

	/**********************************************************
	* @brief     : 軸の表示色を取得する.
	* @param[in] : Axis      表示する軸.
	* @param[in] : Highlight ホバー・ドラッグ中ならtrue.
	* @return    : 軸の表示色.
	**********************************************************/
	DirectX::XMFLOAT3 GizmoAxisColor(LevelEditor::eGizmoAxis Axis, bool Highlight) noexcept
	{
		switch (Axis)
		{
		case LevelEditor::eGizmoAxis::X:
			return Highlight ? DirectX::XMFLOAT3{ 1.0f, 0.7f, 0.7f } : DirectX::XMFLOAT3{ 1.0f, 0.0f, 0.0f };
		case LevelEditor::eGizmoAxis::Y:
			return Highlight ? DirectX::XMFLOAT3{ 0.7f, 1.0f, 0.7f } : DirectX::XMFLOAT3{ 0.0f, 1.0f, 0.0f };
		default:
			return Highlight ? DirectX::XMFLOAT3{ 0.7f, 0.7f, 1.0f } : DirectX::XMFLOAT3{ 0.0f, 0.0f, 1.0f };
		}
	}

	/**********************************************************
	* @brief     : ワールド座標をスクリーン位置へ投影する.
	* @param[in] : World    投影するワールド座標.
	* @param[in] : ViewProj ビュー射影行列.
	* @param[in] : Viewport 投影先のビューポート.
	* @param[out]: Out      クライアント座標系の位置.
	* @return    : 前方に投影できた場合はtrue.
	**********************************************************/
	bool ProjectToScreen(const DirectX::XMFLOAT3& World, const DirectX::XMMATRIX& ViewProj, const D3D12_VIEWPORT& Viewport, DirectX::XMFLOAT2& Out) noexcept
	{
		const DirectX::XMVECTOR clip = DirectX::XMVector4Transform(
			DirectX::XMVectorSet(World.x, World.y, World.z, 1.0f), ViewProj);
		const float w = DirectX::XMVectorGetW(clip);
		if (w <= 0.0001f) { return false; }
		const float ndc_x = DirectX::XMVectorGetX(clip) / w;
		const float ndc_y = DirectX::XMVectorGetY(clip) / w;
		Out.x = Viewport.TopLeftX + (ndc_x * 0.5f + 0.5f) * Viewport.Width;
		Out.y = Viewport.TopLeftY + (1.0f - (ndc_y * 0.5f + 0.5f)) * Viewport.Height;
		return true;
	}

	/**********************************************************
	* @brief     : 点とスクリーン線分の距離を求める.
	* @param[in] : Point 対象の点.
	* @param[in] : A     線分の始点.
	* @param[in] : B     線分の終点.
	* @return    : 点と線分の距離.
	**********************************************************/
	float PointSegmentDistance(const DirectX::XMFLOAT2& Point, const DirectX::XMFLOAT2& A, const DirectX::XMFLOAT2& B) noexcept
	{
		const float ab_x = B.x - A.x;
		const float ab_y = B.y - A.y;
		const float length_sq = ab_x * ab_x + ab_y * ab_y;
		float t = 0.0f;
		if (length_sq > 0.0f) {
			t = ((Point.x - A.x) * ab_x + (Point.y - A.y) * ab_y) / length_sq;
			t = (t < 0.0f) ? 0.0f : ((t > 1.0f) ? 1.0f : t);
		}
		const float dx = Point.x - (A.x + ab_x * t);
		const float dy = Point.y - (A.y + ab_y * t);
		return std::sqrtf(dx * dx + dy * dy);
	}

	/**********************************************************
	* @brief     : マウス位置を通るワールド空間のレイ方向を求める.
	* @param[in] : Mouse    マウスのクライアント座標.
	* @param[in] : ViewProj ビュー射影行列.
	* @param[in] : Viewport 対象のビューポート.
	* @param[out]: RayDir   正規化したレイの方向.
	* @return    : bool     有効な方向を取得できた場合はtrue.
	**********************************************************/
	bool BuildMouseRayDirection(const DirectX::XMFLOAT2& Mouse, const DirectX::XMMATRIX& ViewProj,
		const D3D12_VIEWPORT& Viewport, DirectX::XMFLOAT3& RayDir) noexcept
	{
		if (Viewport.Width <= 0.0f || Viewport.Height <= 0.0f) { return false; }
		const float ndc_x{ (Mouse.x - Viewport.TopLeftX) / Viewport.Width * 2.0f - 1.0f };
		const float ndc_y{ 1.0f - (Mouse.y - Viewport.TopLeftY) / Viewport.Height * 2.0f };

		DirectX::XMVECTOR determinant{};
		const DirectX::XMMATRIX inverse{ DirectX::XMMatrixInverse(&determinant, ViewProj) };
		const float det{ DirectX::XMVectorGetX(determinant) };
		if (!std::isfinite(det) || det == 0.0f) { return false; }

		const DirectX::XMVECTOR near_point{ DirectX::XMVector4Transform(
			DirectX::XMVectorSet(ndc_x, ndc_y, 0.0f, 1.0f), inverse) };
		const DirectX::XMVECTOR far_point{ DirectX::XMVector4Transform(
			DirectX::XMVectorSet(ndc_x, ndc_y, 1.0f, 1.0f), inverse) };
		const float near_w{ DirectX::XMVectorGetW(near_point) };
		const float far_w{ DirectX::XMVectorGetW(far_point) };
		if (!std::isfinite(near_w) || !std::isfinite(far_w) ||
			std::fabs(near_w) < 0.00001f || std::fabs(far_w) < 0.00001f) { return false; }

		const DirectX::XMVECTOR direction{ DirectX::XMVectorSubtract(
			DirectX::XMVectorDivide(far_point, DirectX::XMVectorReplicate(far_w)),
			DirectX::XMVectorDivide(near_point, DirectX::XMVectorReplicate(near_w))) };
		const float length_sq{ DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(direction)) };
		if (!std::isfinite(length_sq) || length_sq <= 0.0f) { return false; }

		DirectX::XMStoreFloat3(&RayDir, DirectX::XMVector3Normalize(direction));
		return true;
	}

	/**********************************************************
	* @brief     : レイに最も近い軸上のパラメータを求める.
	* @param[in] : RayOrigin  レイの始点.
	* @param[in] : RayDir     正規化されたレイの方向.
	* @param[in] : LineOrigin 軸直線上の点.
	* @param[in] : LineDir    正規化された軸の方向.
	* @param[out]: OutT       軸直線上のパラメータ.
	* @return    : bool     有効なパラメータを取得できた場合はtrue.
	**********************************************************/
	bool ClosestAxisParam(const DirectX::XMFLOAT3& RayOrigin, const DirectX::XMFLOAT3& RayDir,
		const DirectX::XMFLOAT3& LineOrigin, const DirectX::XMFLOAT3& LineDir, float& OutT) noexcept
	{
		const DirectX::XMVECTOR ray_dir = DirectX::XMLoadFloat3(&RayDir);
		const DirectX::XMVECTOR line_dir = DirectX::XMLoadFloat3(&LineDir);
		const DirectX::XMVECTOR w0 = DirectX::XMVectorSubtract(
			DirectX::XMLoadFloat3(&RayOrigin), DirectX::XMLoadFloat3(&LineOrigin));
		const float b = DirectX::XMVectorGetX(DirectX::XMVector3Dot(ray_dir, line_dir));
		const float d = DirectX::XMVectorGetX(DirectX::XMVector3Dot(ray_dir, w0));
		const float e = DirectX::XMVectorGetX(DirectX::XMVector3Dot(line_dir, w0));
		const float denom = 1.0f - b * b;
		if (!std::isfinite(denom) || std::fabs(denom) < 0.00001f) { return false; }
		const float axis_t{ (e - b * d) / denom };
		if (!std::isfinite(axis_t)) { return false; }
		OutT = axis_t;
		return true;
	}

}

// 初期化.
LevelEditor::LevelEditor()
	: m_FileNames         {}
	, m_SelectedFile      {}
	, m_SelectedPath      {}
	, m_MstcFileNames     {}
	, m_CatalogIds        {}
	, m_Objects           {}
	, m_EnemySpawns       {}
	, m_Primitives        {}
	, m_PlayerSpawn       {}
	, m_BossSpawn         {}
	, m_SelectedType      { eSelectedType::None }
	, m_SelectedIndex     { 0 }
	, m_HoverAxis         { eGizmoAxis::None }
	, m_DragAxis          { eGizmoAxis::None }
	, m_DragStartPosition { 0.0f, 0.0f, 0.0f }
	, m_DragStartAxisT    { 0.0f }
	, m_Catalog           {}
	, m_NewFileName       {}
	, m_LintRan           { false }
	, m_LintReport        {}
	, m_OnLevelChanged    {}
	, m_OnFocusRequested  {}
	, m_IsSaveFailed      { false }
	, m_bOpen             { false }
{
	ScanFiles();
	ScanMstcFiles();
	ScanEnemyDefinitions();

	if (!m_MstcFileNames.empty())
	{
		m_Objects.push_back({ m_MstcFileNames.front(), { 0.0f, 0.0f, 3.0f }, { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } });
	}

	m_PlayerSpawn = { true, { 0.0f, 0.0f, 0.0f }, 0.0f };
	m_BossSpawn   = { true, { 0.0f, 0.0f, 8.0f }, 180.0f };

	LoadSelected(); // 既存JSONがあればその内容で上書きする.
}

// レベル確定時の通知先を設定する.
void LevelEditor::SetOnLevelChanged(std::function<void(const std::filesystem::path&)> Callback)
{
	if (Callback)
	{
		auto next = std::make_shared<std::function<void(const std::filesystem::path&)>>(std::move(Callback));
		m_OnLevelChanged = std::move(next);
	}
	else
	{
		m_OnLevelChanged.reset();
	}
}

// カメラフォーカスの通知先を設定する.
void LevelEditor::SetOnFocusRequested(std::function<void(const DirectX::XMFLOAT3&)> Callback)
{
	if (Callback)
	{
		auto next = std::make_shared<std::function<void(const DirectX::XMFLOAT3&)>>(std::move(Callback));
		m_OnFocusRequested = std::move(next);
	}
	else
	{
		m_OnFocusRequested.reset();
	}
}

// 選択中の位置を取得する.
DirectX::XMFLOAT3* LevelEditor::GetSelectedPosition()
{
	switch (m_SelectedType)
	{
	case eSelectedType::Object:
		return m_SelectedIndex < m_Objects.size() ? &m_Objects[m_SelectedIndex].Position : nullptr;
	case eSelectedType::Primitive:
		return m_SelectedIndex < m_Primitives.size() ? &m_Primitives[m_SelectedIndex].Position : nullptr;
	case eSelectedType::EnemySpawn:
		return m_SelectedIndex < m_EnemySpawns.size() ? &m_EnemySpawns[m_SelectedIndex].Position : nullptr;
	case eSelectedType::PlayerSpawn:
		return &m_PlayerSpawn.Position;
	case eSelectedType::BossSpawn:
		return &m_BossSpawn.Position;
	default:
		return nullptr;
	}
}

// 選択中の項目を削除する.
void LevelEditor::DeleteSelected()
{
	switch (m_SelectedType)
	{
	case eSelectedType::Object:
		if (m_SelectedIndex >= m_Objects.size()) { return; }
		m_Objects.erase(m_Objects.begin() + static_cast<std::ptrdiff_t>(m_SelectedIndex));
		m_SelectedType = eSelectedType::None;
		return;
	case eSelectedType::Primitive:
		if (m_SelectedIndex >= m_Primitives.size()) { return; }
		m_Primitives.erase(m_Primitives.begin() + static_cast<std::ptrdiff_t>(m_SelectedIndex));
		m_SelectedType = eSelectedType::None;
		return;
	case eSelectedType::EnemySpawn:
		if (m_SelectedIndex >= m_EnemySpawns.size()) { return; }
		m_EnemySpawns.erase(m_EnemySpawns.begin() + static_cast<std::ptrdiff_t>(m_SelectedIndex));
		m_SelectedType = eSelectedType::None;
		return;
	default:
		return;
	}
}

// 選択中の項目を複製する.
void LevelEditor::DuplicateSelected()
{
	switch (m_SelectedType)
	{
	case eSelectedType::Object:
		if (m_SelectedIndex >= m_Objects.size()) { return; }
		m_Objects.insert(m_Objects.begin() + static_cast<std::ptrdiff_t>(m_SelectedIndex) + 1, m_Objects[m_SelectedIndex]);
		return;
	case eSelectedType::Primitive:
		if (m_SelectedIndex >= m_Primitives.size()) { return; }
		m_Primitives.insert(m_Primitives.begin() + static_cast<std::ptrdiff_t>(m_SelectedIndex) + 1, m_Primitives[m_SelectedIndex]);
		return;
	case eSelectedType::EnemySpawn:
		if (m_SelectedIndex >= m_EnemySpawns.size()) { return; }
		m_EnemySpawns.insert(m_EnemySpawns.begin() + static_cast<std::ptrdiff_t>(m_SelectedIndex) + 1, m_EnemySpawns[m_SelectedIndex]);
		return;
	default:
		return;
	}
}

// 移動ギズモを操作・描画する.
void LevelEditor::UpdateGizmo()
{
	DirectX::XMFLOAT3* p_position = GetSelectedPosition();
	if (p_position == nullptr) {
		m_HoverAxis = eGizmoAxis::None;
		m_DragAxis = eGizmoAxis::None;
		return;
	}

	CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>();
	CameraBase* p_camera = p_camera_manager != nullptr ? p_camera_manager->GetActive() : nullptr;
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	DebugColliderRenderer* p_renderer = ServiceLocator::Get<DebugColliderRenderer>();
	if (p_camera == nullptr || p_dx12 == nullptr || p_dx12->GetMainViewport() == nullptr) {
		m_HoverAxis = eGizmoAxis::None;
		m_DragAxis = eGizmoAxis::None;
		return;
	}

	const D3D12_VIEWPORT viewport = *p_dx12->GetMainViewport();
	const DirectX::XMMATRIX view_proj = p_camera->GetViewProjMatrix();
	const DirectX::XMFLOAT3 origin = *p_position;

	DirectX::XMFLOAT2 origin_screen{};
	if (!ProjectToScreen(origin, view_proj, viewport, origin_screen)) {
		m_HoverAxis = eGizmoAxis::None;
		m_DragAxis = eGizmoAxis::None;
		return;
	}

	const DirectX::XMFLOAT2 mouse = Input::GetClientCursorPosition();

	if (m_DragAxis == eGizmoAxis::None) {
		m_HoverAxis = eGizmoAxis::None;
		if (!ImGui::GetIO().WantCaptureMouse && Input::IsCursorInWindow()) {
			float best_distance = GIZMO_HOVER_THRESHOLD_PX;
			for (eGizmoAxis axis : GIZMO_AXES) {
				const DirectX::XMFLOAT3 dir = GizmoAxisDir(axis);
				const DirectX::XMFLOAT3 tip{ origin.x + dir.x * GIZMO_LENGTH, origin.y + dir.y * GIZMO_LENGTH, origin.z + dir.z * GIZMO_LENGTH };
				DirectX::XMFLOAT2 tip_screen{};
				if (!ProjectToScreen(tip, view_proj, viewport, tip_screen)) { continue; }
				const float distance = PointSegmentDistance(mouse, origin_screen, tip_screen);
				if (distance <= best_distance) {
					best_distance = distance;
					m_HoverAxis = axis;
				}
			}

			if (m_HoverAxis != eGizmoAxis::None && Input::IsKeyDown(VK_LBUTTON)) {
				DirectX::XMFLOAT3 ray_dir{};
				float axis_t{};
				if (BuildMouseRayDirection(mouse, view_proj, viewport, ray_dir) &&
					ClosestAxisParam(p_camera->GetPosition(), ray_dir, origin, GizmoAxisDir(m_HoverAxis), axis_t)) {
					// 開始位置を取得できたときだけドラッグを始める.
					m_DragStartPosition = origin;
					m_DragStartAxisT = axis_t;
					m_DragAxis = m_HoverAxis;
				}
			}
		}
	}
	else {
		// ドラッグ継続はパネル上でも止めない(開始だけImGui操作と競合させない).
		if (!Input::IsKeyPress(VK_LBUTTON)) {
			m_DragAxis = eGizmoAxis::None;
		}
		else {
			DirectX::XMFLOAT3 ray_dir{};
			const DirectX::XMFLOAT3 drag_dir{ GizmoAxisDir(m_DragAxis) };
			float axis_t{};
			if (BuildMouseRayDirection(mouse, view_proj, viewport, ray_dir) &&
				ClosestAxisParam(p_camera->GetPosition(), ray_dir, m_DragStartPosition, drag_dir, axis_t)) {
				const float delta{ axis_t - m_DragStartAxisT };
				p_position->x = m_DragStartPosition.x + drag_dir.x * delta;
				p_position->y = m_DragStartPosition.y + drag_dir.y * delta;
				p_position->z = m_DragStartPosition.z + drag_dir.z * delta;
			}
		}
		m_HoverAxis = m_DragAxis;
	}

	// 選択中オブジェクトを原点に3軸+矢印を登録する(Inspectorと同じPositionを描画する).
	if (p_renderer != nullptr) {
		const DirectX::XMFLOAT3 draw_origin = *p_position;
		const DirectX::XMFLOAT3 camera_pos = p_camera->GetPosition();
		DirectX::XMVECTOR to_camera = DirectX::XMVectorSubtract(
			DirectX::XMLoadFloat3(&camera_pos), DirectX::XMLoadFloat3(&draw_origin));
		if (DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(to_camera)) < 0.000001f) {
			to_camera = DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
		}
		else {
			to_camera = DirectX::XMVector3Normalize(to_camera);
		}

		for (eGizmoAxis axis : GIZMO_AXES) {
			const DirectX::XMFLOAT3 dir = GizmoAxisDir(axis);
			const bool highlight = (axis == m_HoverAxis) || (axis == m_DragAxis);
			const DirectX::XMFLOAT3 color = GizmoAxisColor(axis, highlight);
			const DirectX::XMFLOAT3 tip{
				draw_origin.x + dir.x * GIZMO_LENGTH,
				draw_origin.y + dir.y * GIZMO_LENGTH,
				draw_origin.z + dir.z * GIZMO_LENGTH };
			p_renderer->RegisterLine(draw_origin, tip, color);

			// 矢印先端はカメラ向きの横ベクトルで開く(真横からの軸は上向きへ倒す).
			DirectX::XMVECTOR side = DirectX::XMVector3Cross(DirectX::XMLoadFloat3(&dir), to_camera);
			if (DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(side)) < 0.000001f) {
				side = DirectX::XMVector3Cross(DirectX::XMLoadFloat3(&dir), DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
			}
			if (DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(side)) < 0.000001f) {
				side = DirectX::XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
			}
			side = DirectX::XMVector3Normalize(side);
			DirectX::XMFLOAT3 side_f{};
			DirectX::XMStoreFloat3(&side_f, side);
			const DirectX::XMFLOAT3 base{
				tip.x - dir.x * GIZMO_ARROW_LENGTH,
				tip.y - dir.y * GIZMO_ARROW_LENGTH,
				tip.z - dir.z * GIZMO_ARROW_LENGTH };
			const DirectX::XMFLOAT3 wing_a{
				base.x + side_f.x * GIZMO_ARROW_WIDTH,
				base.y + side_f.y * GIZMO_ARROW_WIDTH,
				base.z + side_f.z * GIZMO_ARROW_WIDTH };
			const DirectX::XMFLOAT3 wing_b{
				base.x - side_f.x * GIZMO_ARROW_WIDTH,
				base.y - side_f.y * GIZMO_ARROW_WIDTH,
				base.z - side_f.z * GIZMO_ARROW_WIDTH };
			p_renderer->RegisterLine(tip, wing_a, color);
			p_renderer->RegisterLine(tip, wing_b, color);
		}
	}
}

// エディターを表示する.
void LevelEditor::Draw()
{
	if (!m_bOpen) { return; }

	UpdateGizmo();

	// 選択中アイテムのキー操作(テキスト入力中は奪わない).
	if (!ImGui::GetIO().WantTextInput && m_SelectedType != eSelectedType::None) {
		if (Input::IsKeyDown(VK_DELETE)) { DeleteSelected(); }
		if (Input::IsKeyDown('D') && (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) { DuplicateSelected(); }
		if (Input::IsKeyDown('F') && m_OnFocusRequested) {
			const std::shared_ptr<std::function<void(const DirectX::XMFLOAT3&)>> focus_callback = m_OnFocusRequested;
			if (DirectX::XMFLOAT3* p_position = GetSelectedPosition()) { (*focus_callback)(*p_position); }
		}
	}

	DrawHierarchyPanel();
	DrawInspectorPanel();
}

// 配置一覧と保存操作を表示する.
void LevelEditor::DrawHierarchyPanel()
{
	if (!m_bOpen) { return; }

	ImGui::SetNextWindowPos(ImVec2(20.0f, 620.0f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(460.0f, 320.0f), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin(IMGUI_JP("レベル階層###Level Hierarchy"), &m_bOpen)) { ImGui::End(); return; }

	// ----- ファイル選択・保存 -----
	if (!m_FileNames.empty()) {
		std::string previous = m_SelectedFile;
		ImGuiManager::Combo("レベル", m_SelectedFile, m_FileNames);
		if (m_SelectedFile != previous) {
			LoadSelected();
			if (m_OnLevelChanged) {
				const std::shared_ptr<std::function<void(const std::filesystem::path&)>> level_callback = m_OnLevelChanged;
				(*level_callback)(m_SelectedPath);
			}
		}
	}
	else {
		ImGuiManager::Text("Data\\Json\\LevelにJSONが見つかりません.");
	}

	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("再読込"))) {
		ScanFiles();
		ScanMstcFiles();
		ScanEnemyDefinitions();
		LoadSelected();
		m_SelectedType = eSelectedType::None;
	}

	ImGui::SameLine();
	if (m_SelectedFile.empty()) { ImGui::BeginDisabled(); }
	if (ImGui::Button(IMGUI_JP("上書き保存")) && SaveLevel(m_SelectedFile) && m_OnLevelChanged) {
		const std::shared_ptr<std::function<void(const std::filesystem::path&)>> level_callback = m_OnLevelChanged;
		(*level_callback)(m_SelectedPath);
	}
	if (m_SelectedFile.empty()) { ImGui::EndDisabled(); }

	// 新規保存(名前を入力して保存).
	ImGui::InputText(IMGUI_JP("新規ファイル名"), m_NewFileName, sizeof(m_NewFileName));
	if (m_NewFileName[0] != '\0' && ImGui::Button(IMGUI_JP("新規保存"))) {
		std::string new_name = m_NewFileName;
		if (new_name.find(".json") == std::string::npos) { new_name += ".json"; }
		const bool name_is_invalid = new_name.find("..") != std::string::npos ||
			new_name.find('/') != std::string::npos || new_name.find('\\') != std::string::npos;
		if (!name_is_invalid && SaveLevel(std::move(new_name))) {
			ScanFiles();
			std::memset(m_NewFileName, 0, sizeof(m_NewFileName));
			if (m_OnLevelChanged) {
				const std::shared_ptr<std::function<void(const std::filesystem::path&)>> level_callback = m_OnLevelChanged;
				(*level_callback)(m_SelectedPath);
			}
		}
	}

	if (m_IsSaveFailed) { ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), IMGUI_JP("レベルの保存に失敗しました.")); }

	ImGui::Separator();

	// ----- シーンヒエラルキー -----
	if (ImGui::TreeNode(IMGUI_JP("オブジェクト"))) {
		for (size_t i = 0; i < m_Objects.size(); ++i) {
			const std::string label = m_Objects[i].MstcFile + " #" + std::to_string(i);
			const bool selected = m_SelectedType == eSelectedType::Object && m_SelectedIndex == i;
			if (ImGui::Selectable(label.c_str(), selected)) {
				m_SelectedType = eSelectedType::Object;
				m_SelectedIndex = i;
			}
		}
		ImGui::TreePop();
	}
	if (ImGui::TreeNode(IMGUI_JP("基本形状"))) {
		for (size_t i = 0; i < m_Primitives.size(); ++i) {
			char label[64];
			std::snprintf(label, sizeof(label), "%s #%zu", PrimitiveShapeName(m_Primitives[i].Shape), i);
			const bool selected = m_SelectedType == eSelectedType::Primitive && m_SelectedIndex == i;
			if (ImGui::Selectable(label, selected)) {
				m_SelectedType = eSelectedType::Primitive;
				m_SelectedIndex = i;
			}
		}
		ImGui::TreePop();
	}
	if (ImGui::TreeNode(IMGUI_JP("敵の出現位置"))) {
		for (size_t i = 0; i < m_EnemySpawns.size(); ++i) {
			const LevelEnemySpawnDesc& spawn = m_EnemySpawns[i];
			const std::string name = spawn.InstanceName.empty() ? spawn.DefinitionId : spawn.InstanceName;
			const bool selected = m_SelectedType == eSelectedType::EnemySpawn && m_SelectedIndex == i;
			if (ImGui::Selectable((name + " #" + std::to_string(i)).c_str(), selected)) {
				m_SelectedType = eSelectedType::EnemySpawn;
				m_SelectedIndex = i;
			}
		}
		ImGui::TreePop();
	}
	if (ImGui::Selectable(IMGUI_JP("プレイヤーの開始位置"), m_SelectedType == eSelectedType::PlayerSpawn)) {
		m_SelectedType = eSelectedType::PlayerSpawn;
		m_SelectedIndex = 0;
	}
	if (ImGui::Selectable(IMGUI_JP("ボスの開始位置"), m_SelectedType == eSelectedType::BossSpawn)) {
		m_SelectedType = eSelectedType::BossSpawn;
		m_SelectedIndex = 0;
	}

	if (ImGui::Button(IMGUI_JP("オブジェクト追加")) && !m_MstcFileNames.empty()) {
		LevelObjectDesc added{};
		added.MstcFile = m_MstcFileNames.front();
		m_Objects.push_back(added);
	}
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("敵の出現位置を追加")) && !m_CatalogIds.empty()) {
		LevelEnemySpawnDesc added{};
		added.DefinitionId = m_CatalogIds.front();
		m_EnemySpawns.push_back(added);
	}
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("基本形状を追加"))) { m_Primitives.push_back(LevelPrimitiveDesc{}); }
	if (m_CatalogIds.empty()) {
		ImGuiManager::Text("Definitions.jsonが見つかりません.");
	}

	// ----- JSON検証(lint) -----
	if (ImGui::Button(IMGUI_JP("JSON検証")) && !m_SelectedFile.empty()) {
		RunLint();
	}
	ImGui::SameLine();
	if (m_SelectedFile.empty()) {
		ImGuiManager::Text("検証対象のJSONがありません.");
	}
	else if (!m_LintRan) {
		ImGuiManager::Text("未検証(「JSON検証」で実行).");
	}
	else if (m_LintReport.IsClean()) {
		ImGuiManager::Text("問題なし(エラー0件・警告0件).");
	}
	else {
		ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.3f, 1.0f),
			IMGUI_JP("Error %d件 / Warning %d件"),
			static_cast<int>(m_LintReport.ErrorCount()), static_cast<int>(m_LintReport.WarningCount()));

		for (const LevelLintIssue& issue : m_LintReport.Issues) {
			ImGui::TextColored(issue.IsError ? ImVec4(1.0f, 0.45f, 0.35f, 1.0f) : ImVec4(1.0f, 0.85f, 0.35f, 1.0f),
				"%s[%s] %s", issue.IsError ? "E" : "W", issue.Path.c_str(), issue.Message.c_str());
		}
	}

	ImGui::End();
}

// 選択中の項目を編集する.
void LevelEditor::DrawInspectorPanel()
{
	if (!m_bOpen) { return; }

	ImGui::SetNextWindowPos(ImVec2(490.0f, 620.0f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(460.0f, 320.0f), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin(IMGUI_JP("レベル詳細###Level Inspector"), &m_bOpen)) { ImGui::End(); return; }

	ImGui::TextDisabled(IMGUI_JP("ショートカット: Delete=削除  Ctrl+D=複製  F=カメラフォーカス"));
	ImGui::Separator();

	if (m_SelectedType == eSelectedType::None) {
		ImGuiManager::Text("レベル階層から項目を選択してください。");
	}
	else if (m_SelectedType == eSelectedType::Object && m_SelectedIndex < m_Objects.size()) {
		LevelObjectDesc& object = m_Objects[m_SelectedIndex];
		ImGuiManager::Combo("モデル", object.MstcFile, m_MstcFileNames);
		ImGuiManager::Input("位置 X", object.Position.x);
		ImGuiManager::Input("位置 Y", object.Position.y);
		ImGuiManager::Input("位置 Z", object.Position.z);
		ImGuiManager::Input("回転 X（度）", object.RotationDeg.x);
		ImGuiManager::Input("回転 Y（度）", object.RotationDeg.y);
		ImGuiManager::Input("回転 Z（度）", object.RotationDeg.z);
		ImGuiManager::Tweak("拡大率 X", object.Scale.x, 0.01f, 50.0f);
		ImGuiManager::Tweak("拡大率 Y", object.Scale.y, 0.01f, 50.0f);
		ImGuiManager::Tweak("拡大率 Z", object.Scale.z, 0.01f, 50.0f);
		if (ImGui::Button(IMGUI_JP("複製"))) { DuplicateSelected(); }
		if (ImGui::IsItemHovered()) { ImGui::SetTooltip("Ctrl+D"); }
		ImGui::SameLine();
		if (ImGui::Button(IMGUI_JP("削除"))) { DeleteSelected(); }
		if (ImGui::IsItemHovered()) { ImGui::SetTooltip("Delete"); }
	}
	else if (m_SelectedType == eSelectedType::Primitive && m_SelectedIndex < m_Primitives.size()) {
		LevelPrimitiveDesc& primitive = m_Primitives[m_SelectedIndex];
		const char* primitive_shapes[] = {
			PrimitiveShapeName(ePrimitiveShape::Box), PrimitiveShapeName(ePrimitiveShape::Plane),
			PrimitiveShapeName(ePrimitiveShape::Sphere), PrimitiveShapeName(ePrimitiveShape::Cylinder)
		};
		int shape = static_cast<int>(primitive.Shape);
		if (ImGui::Combo(IMGUI_JP("形状"), &shape, primitive_shapes, 4)) { primitive.Shape = static_cast<ePrimitiveShape>(shape); }
		ImGuiManager::Input("位置 X", primitive.Position.x);
		ImGuiManager::Input("位置 Y", primitive.Position.y);
		ImGuiManager::Input("位置 Z", primitive.Position.z);
		ImGuiManager::Input("回転 X（度）", primitive.RotationDeg.x);
		ImGuiManager::Input("回転 Y（度）", primitive.RotationDeg.y);
		ImGuiManager::Input("回転 Z（度）", primitive.RotationDeg.z);
		ImGuiManager::Tweak("拡大率 X", primitive.Scale.x, 0.01f, 50.0f);
		ImGuiManager::Tweak("拡大率 Y", primitive.Scale.y, 0.01f, 50.0f);
		ImGuiManager::Tweak("拡大率 Z", primitive.Scale.z, 0.01f, 50.0f);
		ImGui::ColorEdit4(IMGUI_JP("色"), &primitive.Color.x);
		ImGui::Checkbox(IMGUI_JP("当たり判定あり"), &primitive.HasCollision);
		if (ImGui::Button(IMGUI_JP("複製"))) { DuplicateSelected(); }
		if (ImGui::IsItemHovered()) { ImGui::SetTooltip("Ctrl+D"); }
		ImGui::SameLine();
		if (ImGui::Button(IMGUI_JP("削除"))) { DeleteSelected(); }
		if (ImGui::IsItemHovered()) { ImGui::SetTooltip("Delete"); }
	}
	else if (m_SelectedType == eSelectedType::EnemySpawn && m_SelectedIndex < m_EnemySpawns.size()) {
		LevelEnemySpawnDesc& spawn = m_EnemySpawns[m_SelectedIndex];
		ImGuiManager::Combo("定義ID", spawn.DefinitionId, m_CatalogIds);
		ImGuiManager::Input("配置名", spawn.InstanceName);
		ImGuiManager::Input("位置 X", spawn.Position.x);
		ImGuiManager::Input("位置 Y", spawn.Position.y);
		ImGuiManager::Input("位置 Z", spawn.Position.z);
		ImGuiManager::Input("回転 Y（度）", spawn.RotationDeg.y);
		ImGuiManager::Tweak("拡大率 X", spawn.Scale.x, 0.01f, 10.0f);
		ImGuiManager::Tweak("拡大率 Y", spawn.Scale.y, 0.01f, 10.0f);
		ImGuiManager::Tweak("拡大率 Z", spawn.Scale.z, 0.01f, 10.0f);
		if (ImGui::Button(IMGUI_JP("複製"))) { DuplicateSelected(); }
		if (ImGui::IsItemHovered()) { ImGui::SetTooltip("Ctrl+D"); }
		ImGui::SameLine();
		if (ImGui::Button(IMGUI_JP("削除"))) { DeleteSelected(); }
		if (ImGui::IsItemHovered()) { ImGui::SetTooltip("Delete"); }
	}
	else if (m_SelectedType == eSelectedType::PlayerSpawn) {
		ImGuiManager::CheckBox("プレイヤーの開始位置を指定", m_PlayerSpawn.HasValue);
		ImGuiManager::Input("開始位置 X", m_PlayerSpawn.Position.x);
		ImGuiManager::Input("開始位置 Y", m_PlayerSpawn.Position.y);
		ImGuiManager::Input("開始位置 Z", m_PlayerSpawn.Position.z);
		ImGuiManager::Input("開始向き（度）", m_PlayerSpawn.YawDeg);
	}
	else if (m_SelectedType == eSelectedType::BossSpawn) {
		ImGuiManager::CheckBox("ボスの開始位置を指定", m_BossSpawn.HasValue);
		ImGuiManager::Input("開始位置 X", m_BossSpawn.Position.x);
		ImGuiManager::Input("開始位置 Y", m_BossSpawn.Position.y);
		ImGuiManager::Input("開始位置 Z", m_BossSpawn.Position.z);
		ImGuiManager::Input("開始向き（度）", m_BossSpawn.YawDeg);
	}
	else { m_SelectedType = eSelectedType::None; }

	ImGui::End();
}

// 選択中のレベルを検証する.
void LevelEditor::RunLint()
{
	LevelLint::Options options{};
	options.Catalog = &m_Catalog;

	m_LintReport = LevelLint::RunFile(m_SelectedPath, options);
	m_LintRan   = true;

	if (const size_t errors = m_LintReport.ErrorCount(); errors > 0) {
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogWarning("LevelLint: " + std::to_string(errors) + "件のエラー("
				+ std::to_string(m_LintReport.WarningCount()) + "件の警告): " + m_SelectedPath.string());
		}
	}
}

// レベルファイルの一覧を更新する.
void LevelEditor::ScanFiles()
{
	const std::filesystem::path directory{ JSON_DIR };
	std::error_code error{};
	std::filesystem::create_directories(directory, error); // 無ければ作る(保存先の確保).
	m_FileNames = ScanFileNames(directory, ".json");

	if (m_FileNames.empty()) {
		m_SelectedFile.clear();
		m_SelectedPath.clear();
		return;
	}

	if (std::find(m_FileNames.begin(), m_FileNames.end(), m_SelectedFile) == m_FileNames.end()) {
		m_SelectedFile = m_FileNames.front();
	}
	m_SelectedPath = directory / m_SelectedFile;
}

// 配置可能なモデルの一覧を更新する.
void LevelEditor::ScanMstcFiles()
{
	m_MstcFileNames = ScanFileNames(MSTC_DIR, ".mstc");
}

// 敵定義の一覧を更新する.
void LevelEditor::ScanEnemyDefinitions()
{
	// カタログをJSONから再読込し、コンボ候補のID一覧を更新する.
	m_Catalog.Load(ENEMY_DEFINITION_JSON);
	m_CatalogIds = m_Catalog.GetIds();
	std::sort(m_CatalogIds.begin(), m_CatalogIds.end());
}

// 選択中のレベルを読み込む.
void LevelEditor::LoadSelected()
{
	if (m_SelectedFile.empty()) { return; }

	m_SelectedPath = std::filesystem::path(JSON_DIR) / m_SelectedFile;

	LevelDesc desc = LoadLevelJson(m_SelectedPath);

	m_Objects     = std::move(desc.Objects);
	m_EnemySpawns = std::move(desc.EnemySpawns);
	m_Primitives  = std::move(desc.Primitives);
	m_PlayerSpawn = desc.PlayerSpawn;
	m_BossSpawn   = desc.BossSpawn;
	m_SelectedType = eSelectedType::None;
	m_SelectedIndex = 0;

	if (m_Objects.empty() && !m_MstcFileNames.empty())
	{
		m_Objects.push_back({ m_MstcFileNames.front(), { 0.0f, 0.0f, 3.0f }, { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } });
	}

	RunLint();
}

// 編集中のレベルを保存する.
bool LevelEditor::SaveLevel(std::string FileName)
{
	if (FileName.empty()) { return false; }

	std::filesystem::path path{ std::filesystem::path{ JSON_DIR } / FileName };

	// 未知の敵IDは警告の上そのまま保存する(Editor単体では判定を潰さないため.
	// 読込側はカタログと照合して安全に扱う).
	if (const int unknown = CountUnknownEnemyIds(m_EnemySpawns, m_Catalog); unknown > 0)
	{
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogWarning("LevelEditor: " + std::to_string(unknown) + "個の未登録敵IDが含まれています");
		}
	}

	LevelDesc desc{};
	desc.Objects     = m_Objects;
	desc.EnemySpawns = m_EnemySpawns;
	desc.Primitives  = m_Primitives;
	desc.PlayerSpawn = m_PlayerSpawn;
	desc.BossSpawn   = m_BossSpawn;

	const bool saved{ LevelData::WriteToFile(path, desc) };
	m_IsSaveFailed = !saved;
	if (!saved) { return false; }

	// 保存に成功したファイルを選択し、その内容を検証する.
	m_SelectedFile = std::move(FileName);
	m_SelectedPath = std::move(path);
	RunLint();
	return true;
}

// 現在編集中の配置・スポーン設定をLevelDescとして取得する.
LevelDesc LevelEditor::BuildLevelDesc() const
{
	LevelDesc desc{};
	desc.Objects     = m_Objects;
	desc.EnemySpawns = m_EnemySpawns;
	desc.Primitives  = m_Primitives;
	desc.PlayerSpawn = m_PlayerSpawn;
	desc.BossSpawn   = m_BossSpawn;
	return desc;
}

// レベルJSONを読み込む.
LevelDesc LevelEditor::LoadLevelJson(const std::filesystem::path& Path)
{
	return LevelData::LoadFromFile(Path);
}
