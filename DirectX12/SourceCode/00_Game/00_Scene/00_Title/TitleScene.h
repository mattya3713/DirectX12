#pragma once

#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "00_Game/00_Scene/00_Base/SceneBase.h"
#include "00_Game/10_Object/30_UIObject/UILayoutModel.h"
#include "99_Utility/ComPtr/ComPtr.h"

class MainScene;
class SpriteRenderer;
struct ID3D12Resource;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : タイトル画面と戦闘への遷移を管理する.
* @pattern   : State.
**********************************************************************************/
class TitleScene final : public SceneBase
{
public:
	TitleScene();
	~TitleScene() noexcept override;

	void Initialize() override;

	void Create() override;

	void Update() override;

	void LateUpdate() override;

	void Draw() override;

	void DrawOverlay();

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
	static float* FindProperty(UIElementDesc& Element, const std::string& Property);

	/**********************************************************
	* @brief     : 補間曲線上の値を取得する.
	* @param[in] : Curve    曲線の制御点.
	* @param[in] : Progress 補間の進行度.
	* @return    : float    補間後の進行度.
	**********************************************************/
	static float Ease(const std::array<float, 4>& Curve, float Progress) noexcept;

	/**********************************************************
	* @brief     : 指定した演出を再生する.
	* @param[in] : Name    演出名.
	* @param[in] : Initial 初期値を先頭キーに合わせるか.
	**********************************************************/
	void StartMotion(const std::string& Name, bool Initial = false);

	// 演出を経過時間分進める.
	void UpdateMotions(float DeltaMs);

	void ResetState();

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
