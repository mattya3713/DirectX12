#pragma once

#include "00_Game/00_Scene/00_Base/SceneBase.h"
#include "00_Game/00_Scene/10_Main/MainScene.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/10_Object/30_UIObject/UILayoutModel.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/20_Render/Sprite/SpriteRenderer.h"
#include "99_Utility/FileManager/FileManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : タイトル画面と戦闘への遷移を管理する.
* @pattern   : State.
**********************************************************************************/
class TitleScene final : public SceneBase
{
public:
	TitleScene()
		: SceneBase             ( )
		, m_Layout              { }
		, m_Motion              { }
		, m_SortedIds           { }
		, m_Tracks              { }
		, m_Textures            { }
		, m_upMainScene         { nullptr }
		, m_upSpriteRenderer    { nullptr }
		, m_ConfirmMs           { 0.0f }
		, m_Selected            { 0 }
		, m_PreviousAxis        { 0 }
		, m_IsConfirmReleased   { false }
		, m_IsTransitionPending { false }
		, m_IsConfirming        { false }
		, m_IsBattleStarted     { false }
	{
	}

	void Initialize() override { ResetState(); }

	void Create() override
	{
		ResetState();
		DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
		if (!p_dx12) { return; }
		// タイトル背景として戦闘シーンを準備.
		m_upMainScene = std::make_unique<MainScene>();
		m_upMainScene->Initialize();
		m_upMainScene->Create();
		m_upMainScene->BeginTitlePresentation();
		m_upSpriteRenderer = std::make_unique<SpriteRenderer>(*p_dx12);
		// メニューの配置と画像を読み込む.
		m_Layout.FromJson(FileManager::JsonLoad("Data/Json/UI/title_menu_layout.json"));
		m_Motion = FileManager::JsonLoad("Data/Json/UI/title_menu_motion.json");
		m_SortedIds = m_Layout.GetSortedIdsByLayer();
		m_Textures.clear();
		for (const UIElementDesc& element : m_Layout.Elements) {
			if (!element.ImageId.empty() && m_Textures.find(element.ImageId) == m_Textures.end()) {
				m_Textures.emplace(element.ImageId, p_dx12->GetTextureByPath(element.ImageId.c_str()));
			}
		}
		StartMotion("menu_open", true);
	}

	void Update() override
	{
		if (m_IsBattleStarted) { if (m_upMainScene) { m_upMainScene->Update(); } return; }
		if (m_IsTransitionPending) { return; }
		const float delta = GameTime::GetUnscaledDeltaTime();
		const bool has_delta = std::isfinite(delta) && delta > 0.0f;
		const float delta_ms = has_delta ? delta * 1000.0f : 0.0f;
		if (has_delta) { UpdateMotions(delta_ms); }
		// 決定演出の終了後に選択先へ移る.
		if (m_IsConfirming) {
			if (has_delta) { m_ConfirmMs += delta_ms; }
			if (m_upMainScene) { m_upMainScene->UpdateTitlePresentation(m_ConfirmMs, m_Selected == 0, m_ConfirmMs < 80.0f); }
			if (m_Selected == 0 && m_ConfirmMs >= 1220.0f && m_upMainScene) {
				m_upMainScene->EndTitlePresentation();
				m_IsBattleStarted = true;
				m_IsTransitionPending = true;
			}
			else if (m_Selected == 3 && m_ConfirmMs >= 300.0f) {
				m_IsTransitionPending = true;
				PostQuitMessage(0);
			}
			else if (m_Selected == 2 && m_ConfirmMs >= 300.0f) {
				m_Tracks.clear();
				m_Layout.FromJson(FileManager::JsonLoad("Data/Json/UI/title_menu_layout.json"));
				m_IsConfirming = false;
				m_IsConfirmReleased = false;
				StartMotion("menu_open", true);
				StartMotion("select_2");
			}
			return;
		}
		if (m_upMainScene) { m_upMainScene->UpdateTitlePresentation(0.0f, false); }
		VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
		if (!p_pad) { return; }
		// 入力方向の変化でメニューを選択.
		const float axis_y = p_pad->GetAxisInput(VirtualPad::eGameAxisAction::Move).y;
		const int axis = !std::isfinite(axis_y) ? 0 : (axis_y >= 0.5f ? 1 : (axis_y <= -0.5f ? -1 : 0));
		const bool up = p_pad->IsActionDown(VirtualPad::eGameAction::MoveForward) || (axis == 1 && m_PreviousAxis != 1);
		const bool down = p_pad->IsActionDown(VirtualPad::eGameAction::MoveBackward) || (axis == -1 && m_PreviousAxis != -1);
		m_PreviousAxis = axis;
		const int previous = m_Selected;
		if (up && !down) { m_Selected = m_Selected == 3 ? 2 : 0; }
		else if (down && !up) { m_Selected = m_Selected == 0 ? 2 : 3; }
		if (m_Selected != previous) {
			StartMotion("deselect_" + std::to_string(previous));
			StartMotion("select_" + std::to_string(m_Selected));
		}
		// 勝利画面の決定入力を持ち越さない.
		if (!p_pad->IsActionPress(VirtualPad::eGameAction::Cancel)) { m_IsConfirmReleased = true; }
		if (m_IsConfirmReleased && p_pad->IsActionDown(VirtualPad::eGameAction::Cancel) &&
			(m_Selected == 2 || m_Selected == 3 || (m_Selected == 0 && m_upMainScene && m_upMainScene->AreTitleModelsReady()))) {
			m_IsConfirming = true;
			m_ConfirmMs = 0.0f;
			StartMotion("confirm_" + std::to_string(m_Selected));
		}
	}

	void LateUpdate() override { if (m_IsBattleStarted && m_upMainScene) { m_upMainScene->LateUpdate(); } }

	void Draw() override { if (m_upMainScene) { m_upMainScene->Draw(); } }

	void DrawOverlay()
	{
		if (m_IsBattleStarted) { return; }
		DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
		if (!p_dx12 || !m_upSpriteRenderer) { return; }
		ID3D12Resource* p_back_buffer = p_dx12->GetBackBuffer(p_dx12->GetFrameIndex());
		if (!p_back_buffer) { return; }
		const D3D12_RESOURCE_DESC back_buffer = p_back_buffer->GetDesc();
		const float canvas_width = static_cast<float>(back_buffer.Width);
		const float canvas_height = static_cast<float>(back_buffer.Height);
		if (canvas_width <= 0.0f || canvas_height <= 0.0f) { return; }
		// リサイズ後はSpriteRendererの座標基準が古い場合がある.
		const float sprite_scale_x = static_cast<float>(p_dx12->GetBackBufferWidth()) / canvas_width;
		const float sprite_scale_y = static_cast<float>(p_dx12->GetBackBufferHeight()) / canvas_height;
		const float fit = (std::min)(canvas_width / 1280.0f, canvas_height / 720.0f);
		if (!std::isfinite(fit) || fit <= 0.0f) { return; }
		m_upSpriteRenderer->BeginFrame();
		const float origin_x = (canvas_width - 1280.0f * fit) * 0.5f;
		const float origin_y = (canvas_height - 720.0f * fit) * 0.5f;
		// 戦闘開始に合わせて背景の暗さを戻す.
		float shade = 0.70f;
		if (m_IsConfirming && m_Selected == 0) {
			const float progress = std::clamp((m_ConfirmMs - 140.0f) / 900.0f, 0.0f, 1.0f);
			shade *= 1.0f - Ease({ 0.65f, 0.0f, 0.35f, 1.0f }, progress);
		}
		if (shade > 0.0f) {
			MyComPtr<ID3D12Resource> texture = p_dx12->GetTextureByPath("Data/Image/LegacyResult/White.png");
			if (texture) { m_upSpriteRenderer->DrawSprite2D(texture.Get(), 0.0f, 0.0f,
				static_cast<float>(p_dx12->GetBackBufferWidth()), static_cast<float>(p_dx12->GetBackBufferHeight()),
				{ 0.0f, 0.0f, 0.0f, shade }); }
		}
		// レイヤー順にメニュー画像を描画.
		for (const std::string& id : m_SortedIds) {
			const UIElementDesc* p_element = m_Layout.Find(id);
			if (!p_element || !p_element->IsVisible || p_element->Type != "Sprite" || p_element->Width <= 0.0f || p_element->Height <= 0.0f || p_element->ColorA <= 0.0f) { continue; }
			const auto texture = m_Textures.find(p_element->ImageId);
			if (texture == m_Textures.end() || !texture->second) { continue; }
			float x = 0.0f, y = 0.0f;
			UILayoutModel::GetPosition(*p_element, 1280.0f, 720.0f, x, y);
			m_upSpriteRenderer->DrawSprite2D(texture->second.Get(), (origin_x + x * fit) * sprite_scale_x, (origin_y + y * fit) * sprite_scale_y,
				p_element->Width * fit * sprite_scale_x, p_element->Height * fit * sprite_scale_y,
				{ p_element->ColorR, p_element->ColorG, p_element->ColorB, p_element->ColorA });
		}
	}

	// 選択項目の設定.
	int GetSelected() const noexcept { return m_Selected; }
	bool IsTransitionPending() const noexcept { return m_IsTransitionPending; }
	bool IsTitleActive() const noexcept { return !m_IsBattleStarted; }

private:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : タイトル演出のキーフレーム.
	**********************************************************************************/
	struct MotionKey final
	{
		MotionKey() noexcept
			: Time    { 0.0f }
			, Value   { 0.0f }
			, Ease    { }
			, HasEase { false }
		{
		}

		float Time;    // 再生時刻(ミリ秒).
		float Value;   // キーの値.
		std::array<float, 4> Ease; // 補間曲線の制御点(x1, y1, x2, y2).
		bool HasEase;  // 補間曲線の指定があるか.
	};
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : タイトル演出の再生状態.
	**********************************************************************************/
	struct MotionTrack final
	{
		MotionTrack() noexcept
			: pValue  { nullptr }
			, Elapsed { 0.0f }
			, Keys    { }
		{
		}

		float* pValue;               // 更新対象の非所有参照.
		float Elapsed;               // 経過時間(ミリ秒).
		std::vector<MotionKey> Keys; // 再生するキーフレーム.
	};

	/**********************************************************
	* @brief        : 演出対象の値を取得する.
	* @param[in,out]: Element  対象のUI要素.
	* @param[in]    : Property プロパティ名.
	* @return       : float*   対象の値、未対応ならnullptr.
	**********************************************************/
	static float* FindProperty(UIElementDesc& Element, const std::string& Property)
	{
		if (Property == "offset_x") { return &Element.OffsetX; }
		if (Property == "offset_y") { return &Element.OffsetY; }
		if (Property == "width") { return &Element.Width; }
		if (Property == "height") { return &Element.Height; }
		if (Property == "rotation") { return &Element.RotationDeg; }
		if (Property == "color_r") { return &Element.ColorR; }
		if (Property == "color_g") { return &Element.ColorG; }
		if (Property == "color_b") { return &Element.ColorB; }
		if (Property == "color_a") { return &Element.ColorA; }
		return nullptr;
	}

	/**********************************************************
	* @brief     : 補間曲線上の値を取得する.
	* @param[in] : Curve    曲線の制御点.
	* @param[in] : Progress 補間の進行度.
	* @return    : float    補間後の進行度.
	**********************************************************/
	static float Ease(const std::array<float, 4>& Curve, float Progress) noexcept
	{
		float lo{ 0.0f };
		float hi{ 1.0f };
		for (int index{ 0 }; index < 24; ++index) {
			const float t{ (lo + hi) * 0.5f };
			const float x = 3.0f * (1.0f - t) * (1.0f - t) * t * Curve[0] + 3.0f * (1.0f - t) * t * t * Curve[2] + t * t * t;
			if (x < Progress) { lo = t; } else { hi = t; }
		}
		const float t{ (lo + hi) * 0.5f };
		return 3.0f * (1.0f - t) * (1.0f - t) * t * Curve[1] + 3.0f * (1.0f - t) * t * t * Curve[3] + t * t * t;
	}

	/**********************************************************
	* @brief     : 指定した演出を再生する.
	* @param[in] : Name    演出名.
	* @param[in] : Initial 初期値を先頭キーに合わせるか.
	**********************************************************/
	void StartMotion(const std::string& Name, bool Initial = false)
	{
		if (!m_Motion.contains("animations") || !m_Motion["animations"].is_array()) { return; }
		for (const auto& animation : m_Motion["animations"]) {
			if (animation.value("name", "") != Name || !animation.contains("tracks")) { continue; }
			for (const auto& data : animation["tracks"]) {
				UIElementDesc* p_element = m_Layout.Find(data.value("element", ""));
				if (!p_element || !data.contains("keys") || !data["keys"].is_array()) { continue; }
				float* p_value = FindProperty(*p_element, data.value("property", ""));
				if (!p_value) { continue; }
				MotionTrack track{};
				track.pValue = p_value;
				for (const auto& key_data : data["keys"]) {
					MotionKey key{};
					key.Time = key_data.value("t", 0.0f);
					key.Value = key_data.value("v", 0.0f);
					if (key_data.contains("ease") && key_data["ease"].is_array() && key_data["ease"].size() == 4) {
						for (std::size_t i = 0; i < 4; ++i) { key.Ease[i] = key_data["ease"][i].get<float>(); }
						key.HasEase = true;
					}
					track.Keys.push_back(key);
				}
				if (track.Keys.empty()) { continue; }
				m_Tracks.erase(std::remove_if(m_Tracks.begin(), m_Tracks.end(), [p_value](const MotionTrack& Track) { return Track.pValue == p_value; }), m_Tracks.end());
				if (Initial) { *p_value = track.Keys.front().Value; }
				else if (track.Keys.size() > 1 && track.Keys.front().Time == 0.0f) { track.Keys.front().Value = *p_value; }
				if (track.Keys.size() == 1) { *p_value = track.Keys.front().Value; }
				else { m_Tracks.push_back(std::move(track)); }
			}
			return;
		}
	}

	// 演出を経過時間分進める.
	void UpdateMotions(float DeltaMs)
	{
		for (MotionTrack& track : m_Tracks) {
			track.Elapsed += DeltaMs;
			const MotionKey* p_first = &track.Keys.front();
			if (track.Elapsed <= p_first->Time) { *track.pValue = p_first->Value; continue; }
			for (std::size_t i = 1; i < track.Keys.size(); ++i) {
				const MotionKey& next = track.Keys[i];
				if (track.Elapsed <= next.Time) {
					const float duration = next.Time - p_first->Time;
					float progress = duration > 0.0f ? (track.Elapsed - p_first->Time) / duration : 1.0f;
					if (next.HasEase) { progress = Ease(next.Ease, progress); }
					*track.pValue = p_first->Value + (next.Value - p_first->Value) * progress;
					break;
				}
				p_first = &next;
				*track.pValue = next.Value;
			}
		}
		m_Tracks.erase(std::remove_if(m_Tracks.begin(), m_Tracks.end(), [](const MotionTrack& Track) { return Track.Elapsed >= Track.Keys.back().Time; }), m_Tracks.end());
	}

	void ResetState()
	{
		m_Selected = 0;
		m_PreviousAxis = 0;
		m_IsConfirmReleased = false;
		m_IsTransitionPending = false;
		m_IsConfirming = false;
		m_IsBattleStarted = false;
		m_ConfirmMs = 0.0f;
		m_Tracks.clear();
		GameTime::SetPaused(false);
		GameTime::SetTimeScale(1.0f, 0.0f);
		if (DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>()) { p_dx12->SetRewindCaptureEnabled(false); }
	}

	UILayoutModel m_Layout; // メニューの配置.
	nlohmann::json m_Motion; // 演出の定義.
	std::vector<std::string> m_SortedIds; // レイヤー順の要素ID.
	std::vector<MotionTrack> m_Tracks; // 再生中の演出.
	std::map<std::string, MyComPtr<ID3D12Resource>> m_Textures; // メニュー画像.
	std::unique_ptr<MainScene> m_upMainScene; // タイトル背景と戦闘シーン.
	std::unique_ptr<SpriteRenderer> m_upSpriteRenderer; // メニュー描画.
	float m_ConfirmMs; // 決定演出の経過時間(ミリ秒).
	int m_Selected;     // 選択中の項目.
	int m_PreviousAxis; // 前回の入力方向.
	bool m_IsConfirmReleased;   // 決定入力が一度離されたか.
	bool m_IsTransitionPending; // シーン切替待ちか.
	bool m_IsConfirming;        // 決定演出中か.
	bool m_IsBattleStarted;     // 戦闘を開始したか.
};
