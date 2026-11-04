#pragma once

#if _DEBUG

#include <string>
#include <vector>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : プレイ中の状態を記録しCSVへ保存する.
* @pattern   : Singleton.
**********************************************************************************/

class PlaytestRecorder final
{
public:
	// 記録機能を取得する.
	static PlaytestRecorder& Instance();

	// 記録開始/停止をトグルする(停止時にCSVへ保存する).
	void Toggle();

	// 毎フレーム呼ぶ(MainScene::Updateの_DEBUGブロックから呼ぶ想定).
	void Tick();

	// ImGui表示(記録状態・イベント履歴・保存先).
	void DrawImGui();

	// 記録状態の取得.
	bool IsRecording() const noexcept { return m_IsRecording; }

	// 表示状態の取得.
	bool& OpenRef() noexcept { return m_IsOpen; }

private:
	PlaytestRecorder();
	~PlaytestRecorder() = default;

	PlaytestRecorder(const PlaytestRecorder&)            = delete;
	PlaytestRecorder& operator=(const PlaytestRecorder&) = delete;
	PlaytestRecorder(PlaytestRecorder&&)                 = delete;
	PlaytestRecorder& operator=(PlaytestRecorder&&)      = delete;

	// 停止時にこれまでの記録をCSVファイルへ書き出す.
	bool SaveToCsv();

private:
	std::vector<std::string> m_CsvLines; // CSVの記録行.
	std::vector<std::string> m_Events;   // 状態遷移とHP変化の履歴.
	int   m_Frame;                       // 記録フレーム数.
	float m_ElapsedTime;                 // 記録時間(秒).
	float m_PrevPlayerHp;                // 前フレームのプレイヤーHP.
	float m_PrevBossHp;                  // 前フレームのボスHP.
	std::string m_PrevPlayerState;       // 前フレームのプレイヤーステート.
	std::string m_PrevBossState;         // 前フレームのボスステート.
	std::string m_LastSavePath;          // 最後に保存したCSVのパス.
	bool m_IsRecording;                  // 記録中か.
	bool m_IsSavePending;                // 保存に失敗した記録があるか.
	bool m_IsOpen;                       // 画面を表示するか.
};

#endif // _DEBUG
