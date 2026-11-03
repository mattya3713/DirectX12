#pragma once

#include <array>
#include <chrono>
#include <map>
#include <string>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : CPU/GPUフレームタイム計測(簡易プロファイラ).
*            : CPUはRAIIのScopedTimer、GPUはDirectX12が持つタイムスタンプクエリを
*            : 利用する。計測結果はProfiler::DrawImGui()の一覧パネルで確認できる.
**********************************************************************************/

class Profiler final
{
public:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : スコープ内のCPU時間を計測する.
	* @pattern   : RAII.
	**********************************************************************************/
	class ScopedTimer final
	{
	public:
		explicit ScopedTimer(const char* pLabel);
		~ScopedTimer();

		ScopedTimer(const ScopedTimer&)            = delete;
		ScopedTimer& operator=(const ScopedTimer&) = delete;

	private:
		const char* m_pLabel;
		std::chrono::steady_clock::time_point m_Start;
	};

	// 区間計測の対象(MainSceneのUpdate内訳用).
	enum class eTraceStage
	{
		DeviceUpdate,
		AttachPlayer,
		AttachBoss,
		PlayerUpdate,
		BossUpdate,
		AttachCpuCopy,
		AttachMotionInit,
		AttachResources,
		FramePreparation,
		DebugBridgePump,
		DockHost,
		SceneManagerUpdate,
		CollisionDetection,
		SoundUpdate,
		AiCommandPoll,
		TimeUpdate,
		InputUpdate,
		ImGuiNewFrame,
		ImGuiDx12NewFrame,
		ImGuiWin32NewFrame,
		ImGuiCoreNewFrame,
		InputKeyboard,
		InputMouse,
		InputControllers,
		Count
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : スコープ内の区間時間を計測する.
	* @pattern   : RAII.
	**********************************************************************************/
	class TraceScope final
	{
	public:
		explicit TraceScope(eTraceStage Stage) noexcept;
		~TraceScope() noexcept;

		TraceScope(const TraceScope&)            = delete;
		TraceScope& operator=(const TraceScope&) = delete;

	private:
		eTraceStage m_Stage;                         // 計測対象.
		std::chrono::steady_clock::time_point m_Start; // 開始時刻.
		bool m_Active;                               // 計測中.
		unsigned long long m_PreparationStartCycles; // 開始時のCPUサイクル.
		unsigned long m_PreparationStartFaults;      // 開始時のページフォルト数.
		bool m_HasPreparationCycles;                 // CPUサイクル取得済み.
		bool m_HasPreparationFaults;                 // ページフォルト数取得済み.
	};

	// シングルトン取得(ServiceLocatorには登録せず、計測専用として直接参照する).
	static Profiler& Instance();

	// フレームの先頭で呼ぶ(前フレームのCPU結果と実時間を保存する).
	void BeginFrame();

	// フレーム末尾で呼ぶ(待ち時間を渡して任意トレースへ1行足す).
	void EndFrame(float ResourceWaitMs, float FramePacingMs);

	// CPU計測結果を記録する(ScopedTimerから呼ぶ).
	void RecordCpuMilliseconds(const char* pLabel, float Milliseconds);

	bool IsTraceEnabled() const noexcept;

	void RecordTraceStage(eTraceStage Stage, float Milliseconds) noexcept;

	// GPUスコープの開始/終了(DirectX12のタイムスタンプクエリを積む).
	// 同じラベルは同じスロットに対応づけられる.
	void GpuBegin(const char* pLabel);
	void GpuEnd(const char* pLabel);

	// 計測結果のImGui表示("Profiler"ウィンドウ. m_bOpenがfalseの間は即returnする).
	void DrawImGui();

	// 表示状態への参照(Window一覧メニューのチェックボックスから直接束縛する).
	bool& OpenRef() noexcept { return m_bOpen; }

private:
	Profiler();
	~Profiler() = default;

	Profiler(const Profiler&)            = delete;
	Profiler& operator=(const Profiler&) = delete;
	Profiler(Profiler&&)                 = delete;
	Profiler& operator=(Profiler&&)      = delete;

private:
	static constexpr float kDisplayRefreshInterval = 0.5f; // 表示スナップショットの更新間隔.
	float m_TraceGpuMilliseconds = 0.0f;
	bool m_HasTraceGpuSample = false;

	std::chrono::steady_clock::time_point m_PreviousFrameTime {};
	bool m_IsFrameTimeStarted = false;
	float m_FrameIntervalMs = -1.0f; // 開始間隔の実測値(初回は-1).
	unsigned int m_DisplayFrameCount = 0;
	std::map<std::string, float> m_PreviousCpuMilliseconds;
	std::map<std::string, float> m_CpuMilliseconds; // CPU計測結果(ラベル→ms).
	std::array<float, static_cast<size_t>(eTraceStage::Count)> m_TraceStages{}; // 区間計測結果(今フレーム分. 未計測は-1. BeginFrameで-1埋め).
	long long m_PreparationThreadCycles = -1; // PreparationのスレッドCPUサイクル数(生値. 未計測は-1).
	long long m_PreparationProcessFaults = -1; // 他スレッドのPageFaultも含む(未計測は-1).
	bool m_bOpen = false; // 表示中か(既定はDebugのみ表示. Windowメニューから切り替える).
	float m_DisplayRefreshTimer = 0.0f; // 表示更新用の実経過時間.
	float m_DisplayFps = 0.0f; // 表示用FPS(スナップショット).
	float m_DisplayDeltaMs = 0.0f; // 表示用デルタタイム(ms. スナップショット).
	std::map<std::string, float> m_DisplayCpuMilliseconds; // 表示用CPU計測結果(ラベル→ms).
	std::map<std::string, float> m_DisplayGpuMilliseconds; // 表示用GPU計測結果(ラベル→ms. 負値はDirectX12::GpuTiming定数).
};
