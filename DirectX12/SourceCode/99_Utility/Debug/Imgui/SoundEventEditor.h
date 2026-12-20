#pragma once

#include <chrono>
#include <string>
#include <unordered_map>
#include <vector>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : サウンドイベントの編集と再生を行う.
**********************************************************************************/

class SoundEventEditor final
{
public:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : サウンドイベント1件の設定.
	**********************************************************************************/
	struct SoundEventData final
	{
		std::string Name;              // イベント名(例: attack_hit).
		std::string FileName;          // 音声ファイル名(拡張子無し. SoundManagerのキー).
		float       Volume     = 1.0f; // 音量(0.0〜1.0).
		float       Pitch      = 1.0f; // ピッチ.
		int         MaxVoices  = 1;    // 同時再生数上限.
		float       Cooldown   = 0.1f; // 再発までの最低間隔(秒).
		bool        IsLoop     = false; // ループ再生するか.

		// 設定を初期値に戻す.
		void Reset() noexcept
		{
			Name.clear();
			FileName.clear();
			Volume     = 1.0f;
			Pitch      = 1.0f;
			MaxVoices  = 1;
			Cooldown   = 0.1f;
			IsLoop     = false;
		}
	};

	SoundEventEditor();
	~SoundEventEditor() = default;

	SoundEventEditor(const SoundEventEditor&) = delete;
	SoundEventEditor& operator=(const SoundEventEditor&) = delete;

	// 毎フレーム呼ぶ(DebugビルドのMainSceneから). m_bOpenがfalseの間は即returnする.
	void Draw();

	// イベント名を指定して再生する(Cooldown中なら無視. Combat等から呼ぶ想定).
	static void PlayCombatEvent(const char* Name);

	// イベント名を指定して再生中の音を停止する.
	static void StopCombatEvent(const char* Name);

	// 表示状態の取得.
	bool& OpenRef() noexcept { return m_bOpen; }

	// 既定のプリセットファイルが存在する場合に読み込む.
	bool LoadDefaultPresets();

private:
	// 戦闘イベントを再生する(クールダウンと同時再生数の判定込み).
	void PlayEvent(const SoundEventData& Event);

	// プリセットをData/Json/SoundEventへ保存する.
	bool SavePresets() const;
	// 入力欄の名前でプリセットを読み込む.
	bool LoadPresets();

private:
	std::vector<SoundEventData> m_Events; // 定義済みイベント.
	int m_Selected;                       // 選択中イベント(-1は未選択).
	std::string m_PresetName;             // プリセット名.
	std::unordered_map<std::string, std::chrono::steady_clock::time_point> m_LastPlayed; // イベント名ごとの直近の再生要求時刻(クールダウン中の要求を除く).
	bool m_bOpen;                         // 表示中か.
	bool m_IsSaveFailed;                 // 保存失敗したか.
	bool m_IsLoadFailed;                 // 読込失敗したか.
};
