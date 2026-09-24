#pragma once

#include <chrono>
#include <map>
#include <string>

/**********************************************************************************
* @author    : Coder(閃斬 Production Loop).
* @date      : 2026/08/23.
* @brief     : CPU/GPUフレームタイム計測(簡易プロファイラ).
*            : CPUはRAIIのScopedTimer、GPUはDirectX12が持つタイムスタンプクエリを
*            : 利用する。計測結果はProfiler::DrawImGui()の一覧パネルで確認できる.
**********************************************************************************/

class Profiler final
{
public:
	// CPU計測用のRAIIタイマ(スコープを抜けたら結果を記録する).
	class ScopedTimer final
	{
	public:
		explicit ScopedTimer(const char* pLabel);
		~ScopedTimer();

		ScopedTimer(const ScopedTimer&)            = delete;
		ScopedTimer& operator=(const ScopedTimer&) = delete;

	private:
		const char* m_pLabel;
		std::chrono::high_resolution_clock::time_point m_Start;
	};

	// シングルトン取得(ServiceLocatorには登録せず、計測専用として直接参照する).
	static Profiler& Instance();

	// フレームの先頭で呼ぶ(CPU計測結果をクリアし、GPUスロット割当をリセットする).
	void BeginFrame();

	// CPU計測結果を記録する(ScopedTimerから呼ぶ).
	void RecordCpuMilliseconds(const char* pLabel, float Milliseconds);

	// GPUスコープの開始/終了(DirectX12のタイムスタンプクエリを積む).
	// 同じラベルは同じスロットに対応づけられる.
	void GpuBegin(const char* pLabel);
	void GpuEnd(const char* pLabel);

	// 計測結果のImGui表示("Profiler"ウィンドウ. m_bOpenがfalseの間は即returnする).
	void DrawImGui();

	// 表示状態への参照(Window一覧メニューのチェックボックスから直接束縛する).
	bool& OpenRef() noexcept { return m_bOpen; }

private:
	Profiler() = default;
	~Profiler() = default;

	Profiler(const Profiler&)            = delete;
	Profiler& operator=(const Profiler&) = delete;
	Profiler(Profiler&&)                 = delete;
	Profiler& operator=(Profiler&&)      = delete;

private:
	static constexpr float kDisplayRefreshInterval = 0.5f; // 表示スナップショットの更新間隔.

	std::map<std::string, float> m_CpuMilliseconds; // CPU計測結果(ラベル→ms).
	bool m_bOpen = true; // 表示中か(既定は表示. Windowメニューから切り替える).
	float m_DisplayRefreshTimer = kDisplayRefreshInterval; // 表示更新用の積算時間(初回は即更新する).
	float m_DisplayFps = 0.0f; // 表示用FPS(スナップショット).
	float m_DisplayDeltaMs = 0.0f; // 表示用デルタタイム(ms. スナップショット).
	std::map<std::string, float> m_DisplayCpuMilliseconds; // 表示用CPU計測結果(ラベル→ms).
	std::map<std::string, float> m_DisplayGpuMilliseconds; // 表示用GPU計測結果(ラベル→ms. 負値は計測中).
};
