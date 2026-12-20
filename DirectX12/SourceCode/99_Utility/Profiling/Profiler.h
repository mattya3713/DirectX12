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
		explicit ScopedTimer(const char* pLabel) noexcept;
		// 記録に必要なメモリを確保できない場合は欠測とする.
		~ScopedTimer() noexcept;

		ScopedTimer(const ScopedTimer&)            = delete;
		ScopedTimer& operator=(const ScopedTimer&) = delete;

	private:
		const char* m_pLabel; // 計測終了まで有効なラベル(非所有).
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

	/**********************************************************
	* @brief     : フレーム末尾の情報をトレースへ記録する.
	* @param[in] : ResourceWaitMs リソース待ち時間(ms).
	* @param[in] : FramePacingMs  フレーム制御の待ち時間(ms).
	**********************************************************/
	void EndFrame(float ResourceWaitMs, float FramePacingMs);

	/**********************************************************
	* @brief     : CPU計測結果を記録する.
	* @param[in] : pLabel       計測ラベル.
	* @param[in] : Milliseconds 計測時間(ms).
	**********************************************************/
	void RecordCpuMilliseconds(const char* pLabel, float Milliseconds);

	bool IsTraceEnabled() const noexcept;

	/**********************************************************
	* @brief     : 区間計測の結果を記録する.
	* @param[in] : Stage        計測した区間.
	* @param[in] : Milliseconds 計測時間(ms).
	**********************************************************/
	void RecordTraceStage(eTraceStage Stage, float Milliseconds) noexcept;

	// GPUスコープの開始/終了(DirectX12のタイムスタンプクエリを積む).
	// 同じラベルは同じスロットに対応づけられる.
	void GpuBegin(const char* pLabel);
	void GpuEnd(const char* pLabel);

#if _DEBUG
	// BeginDraw後に、再利用するフレーム枠の完了済みGPU区間を読む. 未計測は負値.
	float ReadCompletedGpuScope(const char* pLabel) const;
#endif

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
	static constexpr float DISPLAY_REFRESH_INTERVAL = 0.5f; // 表示スナップショットの更新間隔.
	float m_TraceGpuMilliseconds;
	bool m_HasTraceGpuSample;

	std::chrono::steady_clock::time_point m_PreviousFrameTime;
	bool m_IsFrameTimeStarted;
	float m_FrameIntervalMs; // 開始間隔の実測値(初回は-1).
	unsigned int m_DisplayFrameCount;
	std::map<std::string, float> m_PreviousCpuMilliseconds;
	std::map<std::string, float> m_CpuMilliseconds; // CPU計測結果(ラベル→ms).
	std::array<float, static_cast<size_t>(eTraceStage::Count)> m_TraceStages; // 区間計測結果(今フレーム分. 未計測は-1. BeginFrameで-1埋め).
	long long m_PreparationThreadCycles; // PreparationのスレッドCPUサイクル数(生値. 未計測は-1).
	long long m_PreparationProcessFaults; // 他スレッドのPageFaultも含む(未計測は-1).
	bool m_bOpen; // 表示中か(既定はDebugのみ表示. Windowメニューから切り替える).
	float m_DisplayRefreshTimer; // 表示更新用の実経過時間.
	float m_DisplayFps; // 表示用FPS(スナップショット).
	float m_DisplayDeltaMs; // 表示用デルタタイム(ms. スナップショット).
	std::map<std::string, float> m_DisplayCpuMilliseconds; // 表示用CPU計測結果(ラベル→ms).
	std::map<std::string, float> m_DisplayGpuMilliseconds; // 表示用GPU計測結果(ラベル→ms. 負値はDirectX12::GpuTiming定数).
};
