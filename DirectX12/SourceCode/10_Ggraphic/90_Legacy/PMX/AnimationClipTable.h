#pragma once

#include <string>
#include <unordered_map>

// クリップの再生範囲と速度.
struct AnimationClipData
{
	float StartFrame = 0.0f;
	float EndFrame   = 0.0f;
	float Speed      = 30.0f;
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : アニメーションクリップを名前で管理する.
**********************************************************************************/

class AnimationClipTable final
{
public:
	// 既定の保存先(実行時の作業ディレクトリ基準. AnimationEditorから参照する).
	static constexpr const char* DEFAULT_FILE_PATH = "Data\\Config\\AnimationClips.txt";

public:
	AnimationClipTable() noexcept : m_Clips{} {}
	~AnimationClipTable() = default;

	/**********************************************************
	* @brief     : クリップを登録・上書きする.
	* @param[in] : ClipName クリップ名.
	* @param[in] : Data     再生範囲と速度.
	**********************************************************/
	void Set(const std::string& ClipName, const AnimationClipData& Data);

	// クリップを取得する(未登録ならnullptr).
	const AnimationClipData* Find(const std::string& ClipName) const;

	// 空白区切りのクリップを読み込む。失敗時は一覧を保持する.
	bool Load(const std::string& FilePath);

	// テキストファイルへ書き出す.
	bool Save(const std::string& FilePath) const;

private:
	std::unordered_map<std::string, AnimationClipData> m_Clips; // 名前別クリップ.
};
