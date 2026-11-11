#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/50_Keyframe/KeyframeCamera.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/07.
* @brief     : 登録したカメラの切り替えと再生を管理する.
**********************************************************************************/

class CameraManager final
{
public:
	CameraManager();
	~CameraManager();

	CameraManager(const CameraManager&)            = delete;
	CameraManager& operator=(const CameraManager&) = delete;

	/**********************************************************
	* @brief     : カメラを名前で登録する.
	*            : 同名のカメラは置き換え、使用中なら解除する.
	* @param[in] : Name     登録名.
	* @param[in] : upCamera 登録するカメラ(nullの場合は例外).
	**********************************************************/
	void Register(std::string_view Name, std::unique_ptr<CameraBase> upCamera);

	// アクティブカメラを切り替える(未登録なら例外).
	void SetActive(std::string_view Name);

	// アクティブカメラを取得(未設定ならnullptr).
	CameraBase* GetActive() const noexcept;
	// 登録名からカメラを取得(未登録ならnullptr).
	CameraBase* Find(std::string_view Name) const;

	// アクティブカメラの登録名を取得(デバッグ表示用).
	const std::string& GetActiveName() const noexcept { return m_ActiveName; }

	// アクティブカメラのUpdateを呼び出す.
	void Update();

	/**********************************************************
	* @brief     : 演出カメラを再生し、戻り先があれば終了後に戻す.
	* @param[in] : Name              演出カメラの登録名.
	* @param[in] : Keyframes         再生するキーフレーム列.
	* @param[in] : IsRelativeToFirst 先頭以外を相対座標として扱うか.
	**********************************************************/
	void PlayOneShot(std::string_view Name, std::vector<CameraKeyframe> Keyframes, bool IsRelativeToFirst = false);

private:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/11.
	* @brief     : 所有文字列と文字列ビューを同じ方法でハッシュ化する.
	**********************************************************************************/
	struct CameraNameHash final
	{
		using is_transparent = void;

		// カメラ名のハッシュを求める.
		std::size_t operator()(std::string_view Name) const noexcept
		{
			return std::hash<std::string_view>{}(Name);
		}
	};

	using CameraMap = std::unordered_map<std::string, std::unique_ptr<CameraBase>, CameraNameHash, std::equal_to<>>;

private:
	CameraMap m_Cameras;			// 登録済みカメラ.
	CameraBase* m_pActiveCamera;	// アクティブカメラ(非所有).
	std::unordered_map<std::string, std::optional<std::string>> m_OneShotReturns; // 演出ごとの戻り先.
	std::string m_ActiveName;		// アクティブカメラの登録名(PlayOneShotの戻り先解決用).
};
