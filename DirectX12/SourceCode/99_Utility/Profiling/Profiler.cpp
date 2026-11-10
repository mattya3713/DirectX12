#include "Profiler.h"

#include <algorithm>
#include <array>
#include <vector>

#include "ImGui/imgui.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include <cmath>
#include <cstring>
#include <cstdio>
#include <limits>
#include <windows.h>
#include <psapi.h>

namespace {
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : GPU計測ラベルに対応する開始・終了クエリ.
	**********************************************************************************/
	struct GpuScope final
	{
		std::string Label;          // 計測区間名.
		UINT        StartIndex = 0; // 開始タイムスタンプのインデックス.
		UINT        EndIndex   = 0; // 終了タイムスタンプのインデックス.
	};

	std::map<std::string, UINT>& GpuSlotTable()
	{
		static std::map<std::string, UINT> table;
		return table;
	}

	std::vector<GpuScope>& GpuScopes()
	{
		static std::vector<GpuScope> scopes;
		return scopes;
	}

	constexpr UINT kMaxGpuPairs = 8; // DirectX12::MaxGpuTimestamps / 2.

	constexpr unsigned int kTraceMaxRows = 1200;
	constexpr double kTraceRowIntervalSec = 0.5;
	constexpr DWORD kTracePathCap = 512;
	constexpr wchar_t kTraceEnvName[] = L"SENZAN_PERF_TRACE";
	constexpr char kTraceHeader[] = "sample,elapsed_s,frame_interval_ms,loop_span_ms,resource_wait_ms,frame_pacing_ms,cpu_update_ms,cpu_draw_ms,gpu_completed_frame_ms,working_set_mib,private_commit_mib,system_available_mib,interval_frames,interval_max_loop_ms,interval_max_frame_interval_ms,interval_peak_update_ms,interval_peak_update_frame,interval_peak_device_ms,interval_peak_attach_player_ms,interval_peak_attach_boss_ms,interval_peak_player_ms,interval_peak_boss_ms,interval_peak_attach_cpu_copy_ms,interval_peak_attach_motion_init_ms,interval_peak_attach_resources_ms,interval_max_loop_frame,interval_max_loop_resource_wait_ms,interval_max_loop_pacing_ms,interval_max_loop_update_ms,interval_max_loop_draw_ms,interval_max_loop_frame_interval_ms,interval_peak_preparation_ms,interval_peak_bridge_ms,interval_peak_dock_ms,interval_peak_scene_ms,interval_peak_collision_ms,interval_peak_sound_ms,interval_peak_ai_poll_ms,interval_max_loop_device_ms,interval_max_loop_attach_player_ms,interval_max_loop_attach_boss_ms,interval_max_loop_player_ms,interval_max_loop_boss_ms,interval_max_loop_attach_cpu_copy_ms,interval_max_loop_attach_motion_init_ms,interval_max_loop_attach_resources_ms,interval_max_loop_preparation_ms,interval_max_loop_bridge_ms,interval_max_loop_dock_ms,interval_max_loop_scene_ms,interval_max_loop_collision_ms,interval_max_loop_sound_ms,interval_max_loop_ai_poll_ms,interval_peak_time_update_ms,interval_peak_input_update_ms,interval_peak_imgui_new_frame_ms,interval_max_loop_time_update_ms,interval_max_loop_input_update_ms,interval_max_loop_imgui_new_frame_ms,interval_peak_imgui_dx12_ms,interval_peak_imgui_win32_ms,interval_peak_imgui_core_ms,interval_max_loop_imgui_dx12_ms,interval_max_loop_imgui_win32_ms,interval_max_loop_imgui_core_ms,interval_peak_preparation_thread_cycles,interval_peak_preparation_process_faults,interval_max_loop_preparation_thread_cycles,interval_max_loop_preparation_process_faults,tail_peak_frame,tail_peak_total_ms,tail_peak_self_ms,tail_peak_memory_ms,tail_peak_write_ms,tail_peak_gap_ms,tail_peak_loop_ms,tail_peak_interval_ms,tail_peak_wrote_row,write_peak_frame,write_peak_total_ms,write_peak_self_ms,write_peak_memory_ms,write_peak_write_ms,write_peak_gap_ms,write_peak_loop_ms,write_peak_interval_ms,write_peak_wrote_row,tail_pairs,tail_write_pairs\n";

	// 既存列の末尾に足す入力内訳(ヘッダーは旧行の改行を外して連結する).
	constexpr char kTraceInputHeader[] = ",interval_peak_input_keyboard_ms,interval_peak_input_mouse_ms,interval_peak_input_controllers_ms,interval_max_loop_input_keyboard_ms,interval_max_loop_input_mouse_ms,interval_max_loop_input_controllers_ms\n";

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : フレーム末尾処理のピーク時の計測結果.
	**********************************************************************************/
	struct TailRecord final
	{
		TailRecord() noexcept
			: Frame      { 0 }
			, TotalMs    { -1.0 }
			, SelfMs     { -1.0 }
			, MemoryMs   { -1.0 }
			, WriteMs    { -1.0 }
			, GapMs      { -1.0 }
			, LoopMs     { -1.0 }
			, IntervalMs { -1.0 }
			, WroteRow   { 0 }
		{
		}

		unsigned int Frame;    // ピーク時のフレーム番号.
		double TotalMs;        // 末尾処理の開始から次のフレームまで(ms).
		double SelfMs;         // 末尾処理の実行時間(ms).
		double MemoryMs;       // メモリ情報の取得時間(ms).
		double WriteMs;        // トレースの書き込み時間(ms).
		double GapMs;          // 末尾処理後から次のフレームまで(ms).
		double LoopMs;         // ゲームループの所要時間(ms).
		double IntervalMs;     // フレームの開始間隔(ms).
		unsigned int WroteRow; // 行を書き込んだ場合は1.
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 次のフレームまで保留するフレーム末尾の計測結果.
	**********************************************************************************/
	struct PendingTail final
	{
		PendingTail() noexcept
			: Valid         { false }
			, Entry         { }
			, Exit          { }
			, PreviousBegin { }
			, Frame         { 0 }
			, LoopMs        { -1.0 }
			, MemoryMs      { 0.0 }
			, WriteMs       { 0.0 }
			, WroteRow      { 0 }
		{
		}

		bool Valid; // 保留中の計測が有効か.
		std::chrono::steady_clock::time_point Entry;         // 末尾処理の開始時刻.
		std::chrono::steady_clock::time_point Exit;          // 末尾処理の終了時刻.
		std::chrono::steady_clock::time_point PreviousBegin; // 対象フレームの開始時刻.
		unsigned int Frame;    // 対象フレームの番号.
		double LoopMs;         // ゲームループの所要時間(ms).
		double MemoryMs;       // メモリ情報の取得時間(ms).
		double WriteMs;        // トレースの書き込み時間(ms).
		unsigned int WroteRow; // 行を書き込んだ場合は1.
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : フレームの計測結果と出力ファイルを管理する.
	**********************************************************************************/
	struct PerfTrace final
	{
		PerfTrace() noexcept
			: File                             { INVALID_HANDLE_VALUE }
			, Checked                          { false }
			, Enabled                          { false }
			, Warned                           { false }
			, Samples                          { 0 }
			, StartTime                        { }
			, LastRowTime                      { }
			, HasLastRow                       { false }
			, FrameOrdinal                     { 0 }
			, IntervalFrames                   { 0 }
			, IntervalMaxLoopMs                { -1.0f }
			, IntervalMaxFrameIntervalMs       { -1.0f }
			, IntervalMaxLoopFrame             { 0 }
			, IntervalMaxLoopResourceWaitMs    { -1.0f }
			, IntervalMaxLoopPacingMs          { -1.0f }
			, IntervalMaxLoopUpdateMs          { -1.0f }
			, IntervalMaxLoopDrawMs            { -1.0f }
			, IntervalMaxLoopFrameIntervalMs   { -1.0f }
			, IntervalPeakUpdateMs             { -1.0f }
			, IntervalPeakUpdateFrame          { 0 }
			, IntervalPeakStages               { }
			, IntervalMaxLoopStages            { }
			, IntervalPeakPreparationThreadCycles { -1 }
			, IntervalPeakPreparationProcessFaults { -1 }
			, IntervalMaxLoopPreparationThreadCycles { -1 }
			, IntervalMaxLoopPreparationProcessFaults { -1 }
			, IntervalTailPeak                 { }
			, IntervalWritePeak                { }
			, IntervalTailPairs                { 0 }
			, IntervalWritePairs               { 0 }
			, PendingSample                    { }
		{
		}
		PerfTrace(const PerfTrace&) = delete;
		PerfTrace& operator=(const PerfTrace&) = delete;
		HANDLE File;             // 出力ファイル.
		bool Checked;            // 出力先を確認済みか.
		bool Enabled;            // 計測出力が有効か.
		bool Warned;             // エラーを通知済みか.
		unsigned int Samples;    // 出力した行数.
		std::chrono::steady_clock::time_point StartTime;   // 計測開始時刻.
		std::chrono::steady_clock::time_point LastRowTime; // 前回の行出力時刻.
		bool HasLastRow;         // 行を出力済みか.
		unsigned int FrameOrdinal; // 完了フレーム通番(ピーク帰属用).
		unsigned int IntervalFrames; // 行出力後の累積フレーム数.
		float IntervalMaxLoopMs; // 区間の最大ループ時間.
		float IntervalMaxFrameIntervalMs; // 区間の最大フレーム間隔.
		unsigned int IntervalMaxLoopFrame; // 最長ループ時のフレーム番号.
		float IntervalMaxLoopResourceWaitMs; // 最長ループ時のリソース待ち(ms).
		float IntervalMaxLoopPacingMs;       // 最長ループ時のフレーム制御待ち(ms).
		float IntervalMaxLoopUpdateMs;       // 最長ループ時の更新時間(ms).
		float IntervalMaxLoopDrawMs;         // 最長ループ時の描画時間(ms).
		float IntervalMaxLoopFrameIntervalMs; // 最長ループ時のフレーム開始間隔(ms).
		float IntervalPeakUpdateMs; // 区間のUpdate最大値.
		unsigned int IntervalPeakUpdateFrame; // ピーク時の通番(無しは0).
		std::array<float, static_cast<size_t>(Profiler::eTraceStage::Count)> IntervalPeakStages; // ピーク時と同フレームの内訳.
		std::array<float, static_cast<size_t>(Profiler::eTraceStage::Count)> IntervalMaxLoopStages; // 最長ループ時と同フレームの内訳.
		long long IntervalPeakPreparationThreadCycles; // Updateピーク時Preparationの生カウンタ.
		long long IntervalPeakPreparationProcessFaults; // Updateピーク時のページフォルト数.
		long long IntervalMaxLoopPreparationThreadCycles; // 最長ループ時Preparationの生カウンタ.
		long long IntervalMaxLoopPreparationProcessFaults; // 最長ループ時のページフォルト数.
		TailRecord IntervalTailPeak; // 区間のtail最大(全指標を同フレームから保存).
		TailRecord IntervalWritePeak; // 区間のWriteFile最大(全指標を同フレームから保存).
		unsigned int IntervalTailPairs;  // 区間内の末尾計測数.
		unsigned int IntervalWritePairs; // 区間内の行出力を含む末尾計測数.
		PendingTail PendingSample; // 次BeginFrameで消費する直前EndFrameの計測.

		~PerfTrace() { Close(); }

		void Close()
		{
			if (File != INVALID_HANDLE_VALUE) { ::CloseHandle(File); File = INVALID_HANDLE_VALUE; }
			Enabled = false;
			PendingSample = PendingTail{}; // 閉じた後に未消費分を出さない.
		}

		void WarnOnce(const wchar_t* pMessage)
		{
			if (!Warned && pMessage) { Warned = true; ::OutputDebugStringW(pMessage); }
		}

		void ResetTailInterval()
		{
			IntervalTailPeak = TailRecord{};
			IntervalWritePeak = TailRecord{};
			IntervalTailPairs = 0;
			IntervalWritePairs = 0;
		}

		void ConsumePendingTail(const std::chrono::steady_clock::time_point& Now)
		{
			if (!PendingSample.Valid) { return; }
			const PendingTail pending = PendingSample;
			PendingSample.Valid = false;
			if (!Enabled) { return; }
			if (!(pending.PreviousBegin <= pending.Entry &&
				pending.Entry <= pending.Exit &&
				pending.Exit <= Now)) { return; }
			const double previous_loop = std::chrono::duration<double, std::milli>(pending.Entry - pending.PreviousBegin).count();
			const double endframe_self = std::chrono::duration<double, std::milli>(pending.Exit - pending.Entry).count();
			const double gap = std::chrono::duration<double, std::milli>(Now - pending.Exit).count();
			const double total_tail = std::chrono::duration<double, std::milli>(Now - pending.Entry).count();
			const double interval = std::chrono::duration<double, std::milli>(Now - pending.PreviousBegin).count();
			if (!std::isfinite(previous_loop) || !std::isfinite(endframe_self) || !std::isfinite(gap) ||
				!std::isfinite(total_tail) || !std::isfinite(interval) || !std::isfinite(pending.LoopMs) ||
				!std::isfinite(pending.MemoryMs) || !std::isfinite(pending.WriteMs)) { return; }
			if (previous_loop < 0.0 || endframe_self < 0.0 || gap < 0.0 || total_tail < 0.0 || interval < 0.0 ||
				pending.LoopMs < 0.0 || pending.MemoryMs < 0.0 || pending.WriteMs < 0.0) { return; }
			// ピークは同じフレームの全指標をまとめて残す(別々の最大値を混ぜない).
			++IntervalTailPairs;
			if (total_tail > IntervalTailPeak.TotalMs) {
				IntervalTailPeak.Frame = pending.Frame;
				IntervalTailPeak.TotalMs = total_tail;
				IntervalTailPeak.SelfMs = endframe_self;
				IntervalTailPeak.MemoryMs = pending.MemoryMs;
				IntervalTailPeak.WriteMs = pending.WriteMs;
				IntervalTailPeak.GapMs = gap;
				IntervalTailPeak.LoopMs = pending.LoopMs;
				IntervalTailPeak.IntervalMs = interval;
				IntervalTailPeak.WroteRow = pending.WroteRow;
			}
			if (pending.WroteRow != 0) {
				++IntervalWritePairs;
				if (pending.WriteMs > IntervalWritePeak.WriteMs) {
					IntervalWritePeak.Frame = pending.Frame;
					IntervalWritePeak.TotalMs = total_tail;
					IntervalWritePeak.SelfMs = endframe_self;
					IntervalWritePeak.MemoryMs = pending.MemoryMs;
					IntervalWritePeak.WriteMs = pending.WriteMs;
					IntervalWritePeak.GapMs = gap;
					IntervalWritePeak.LoopMs = pending.LoopMs;
					IntervalWritePeak.IntervalMs = interval;
					IntervalWritePeak.WroteRow = pending.WroteRow;
				}
			}
		}

		bool EnsureInit(const std::chrono::steady_clock::time_point& Now)
		{
			if (Checked) { return Enabled; }
			Checked = true;
			wchar_t path[kTracePathCap] = {};
			const DWORD needed = ::GetEnvironmentVariableW(kTraceEnvName, path, kTracePathCap);
			if (needed == 0) { return false; }
			if (needed >= kTracePathCap) {
				WarnOnce(L"SENZAN_PERF_TRACE: path too long.\n");
				return false;
			}
			HANDLE file = ::CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (file == INVALID_HANDLE_VALUE) {
				WarnOnce(L"SENZAN_PERF_TRACE: open failed.\n");
				return false;
			}
			char header[sizeof(kTraceHeader) + sizeof(kTraceInputHeader)] = {};
			size_t header_len = sizeof(kTraceHeader) - 1;
			if (header_len > 0 && kTraceHeader[header_len - 1] == '\n') { --header_len; }
			const size_t input_header_len = sizeof(kTraceInputHeader) - 1;
			if (header_len + input_header_len >= sizeof(header)) {
				::CloseHandle(file);
				WarnOnce(L"SENZAN_PERF_TRACE: header too long.\n");
				return false;
			}
			std::memcpy(header, kTraceHeader, header_len);
			std::memcpy(header + header_len, kTraceInputHeader, input_header_len);
			header_len += input_header_len;
			DWORD written = 0;
			const DWORD header_write_len = static_cast<DWORD>(header_len);
			if (!::WriteFile(file, header, header_write_len, &written, nullptr) || written != header_write_len) {
				::CloseHandle(file);
				WarnOnce(L"SENZAN_PERF_TRACE: header write failed.\n");
				return false;
			}
			File = file;
			Enabled = true;
			StartTime = Now;
			Samples = 0;
			HasLastRow = false;
			FrameOrdinal = 0;
			IntervalFrames = 0;
			IntervalMaxLoopMs = -1.0f;
			IntervalMaxFrameIntervalMs = -1.0f;
			IntervalMaxLoopFrame = 0;
			IntervalMaxLoopResourceWaitMs = -1.0f;
			IntervalMaxLoopPacingMs = -1.0f;
			IntervalMaxLoopUpdateMs = -1.0f;
			IntervalMaxLoopDrawMs = -1.0f;
			IntervalMaxLoopFrameIntervalMs = -1.0f;
			IntervalPeakUpdateMs = -1.0f;
			IntervalPeakUpdateFrame = 0;
			IntervalPeakStages.fill(-1.0f);
			IntervalMaxLoopStages.fill(-1.0f);
			IntervalPeakPreparationThreadCycles = -1;
			IntervalPeakPreparationProcessFaults = -1;
			IntervalMaxLoopPreparationThreadCycles = -1;
			IntervalMaxLoopPreparationProcessFaults = -1;
			ResetTailInterval();
			PendingSample = PendingTail{};
			return true;
		}
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : フレーム末尾の計測結果を次のBeginFrameまで保持する.
	* @pattern   : RAII.
	**********************************************************************************/
	// 起動直後と終了時の未消費分は行にならない.
	class EndFrameTailGuard final
	{
	public:
		EndFrameTailGuard(PerfTrace& Trace, const std::chrono::steady_clock::time_point& Entry, unsigned int Frame,
			float LoopSpanMs, const std::chrono::steady_clock::time_point& PreviousBegin) noexcept
			: m_Trace         { Trace }
			, m_Entry         { Entry }
			, m_PreviousBegin { PreviousBegin }
			, m_Frame         { Frame }
			, m_LoopSpanMs    { static_cast<double>(LoopSpanMs) }
			, m_MemoryMs      { 0.0 }
			, m_WriteMs       { 0.0 }
			, m_WroteRow      { false }
		{
		}

		~EndFrameTailGuard() noexcept
		{
			if (!m_Trace.Enabled) { return; }
			const auto exit = std::chrono::steady_clock::now();
			PendingTail& pending = m_Trace.PendingSample;
			pending.Valid = true;
			pending.Entry = m_Entry;
			pending.Exit = exit;
			pending.PreviousBegin = m_PreviousBegin;
			pending.Frame = m_Frame;
			pending.LoopMs = m_LoopSpanMs;
			pending.MemoryMs = m_MemoryMs;
			pending.WriteMs = m_WriteMs;
			pending.WroteRow = m_WroteRow ? 1u : 0u;
		}

		EndFrameTailGuard(const EndFrameTailGuard&) = delete;
		EndFrameTailGuard& operator=(const EndFrameTailGuard&) = delete;

		void SetMemoryMilliseconds(double Milliseconds) noexcept { m_MemoryMs = Milliseconds; }
		void SetRowWriteMilliseconds(double Milliseconds) noexcept { m_WriteMs = Milliseconds; m_WroteRow = true; }

	private:
		PerfTrace& m_Trace; // 計測結果の保存先(非所有).
		std::chrono::steady_clock::time_point m_Entry;         // フレーム末尾処理の開始時刻.
		std::chrono::steady_clock::time_point m_PreviousBegin; // 前フレームの開始時刻.
		unsigned int m_Frame;       // 記録するフレーム番号.
		double m_LoopSpanMs;        // ゲームループの所要時間(ms).
		double m_MemoryMs;          // メモリ情報の取得時間(ms).
		double m_WriteMs;           // トレースの書き込み時間(ms).
		bool m_WroteRow;            // 今回行を書き込んだか.
	};

	PerfTrace& GetPerfTrace()
	{
		static PerfTrace trace;
		return trace;
	}

	// 作業セット/プライベート/空き物理量をMiBで取る(失敗は-1).
	void QueryMemoryMiB(float& OutWorking, float& OutCommit, float& OutAvail)
	{
		OutWorking = -1.0f;
		OutCommit = -1.0f;
		OutAvail = -1.0f;
		PROCESS_MEMORY_COUNTERS_EX counters = {};
		counters.cb = sizeof(counters);
		if (::K32GetProcessMemoryInfo(::GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters))) {
			constexpr double kBytesToMiB = 1048576.0;
			OutWorking = static_cast<float>(static_cast<double>(counters.WorkingSetSize) / kBytesToMiB);
			OutCommit = static_cast<float>(static_cast<double>(counters.PrivateUsage) / kBytesToMiB);
		}
		MEMORYSTATUSEX status = {};
		status.dwLength = sizeof(status);
		if (::GlobalMemoryStatusEx(&status)) {
			constexpr double kBytesToMiB = 1048576.0;
			OutAvail = static_cast<float>(static_cast<double>(status.ullAvailPhys) / kBytesToMiB);
		}
	}
}

Profiler& Profiler::Instance()
{
	static Profiler instance;
	return instance;
}

Profiler::Profiler()
	: m_TraceGpuMilliseconds          { 0.0f }
	, m_HasTraceGpuSample             { false }
	, m_PreviousFrameTime             {}
	, m_IsFrameTimeStarted            { false }
	, m_FrameIntervalMs               { -1.0f }
	, m_DisplayFrameCount             { 0 }
	, m_PreviousCpuMilliseconds       {}
	, m_CpuMilliseconds               {}
	, m_TraceStages                   {}
	, m_PreparationThreadCycles       { -1 }
	, m_PreparationProcessFaults      { -1 }
	, m_bOpen                         { false }
	, m_DisplayRefreshTimer           { 0.0f }
	, m_DisplayFps                    { 0.0f }
	, m_DisplayDeltaMs                { 0.0f }
	, m_DisplayCpuMilliseconds        {}
	, m_DisplayGpuMilliseconds        {}
{
#ifdef _DEBUG
	m_bOpen = true;
#else
	m_bOpen = false;
#endif

	// 起動時の任意上書き(1=表示, 0=非表示). それ以外はビルド既定のまま.
	char flag[8] = {};
	const DWORD length = ::GetEnvironmentVariableA("SENZAN_SHOW_PROFILER", flag, sizeof(flag));
	if (length == 1) {
		if (flag[0] == '1') { m_bOpen = true; }
		else if (flag[0] == '0') { m_bOpen = false; }
	}
}

// フレームの計測を開始.
void Profiler::BeginFrame()
{
	m_HasTraceGpuSample = false;
	m_TraceStages.fill(-1.0f);
	m_PreparationThreadCycles = -1;
	m_PreparationProcessFaults = -1;
	const auto now = std::chrono::steady_clock::now();
	PerfTrace& trace = GetPerfTrace();
	trace.EnsureInit(now);
	trace.ConsumePendingTail(now);
	if (m_IsFrameTimeStarted) {
		m_FrameIntervalMs = std::chrono::duration<float, std::milli>(now - m_PreviousFrameTime).count();
		m_DisplayRefreshTimer += std::chrono::duration<float>(now - m_PreviousFrameTime).count();
		++m_DisplayFrameCount;
	}
	else {
		m_FrameIntervalMs = -1.0f;
	}
	m_PreviousFrameTime = now;
	m_IsFrameTimeStarted = true;
	m_PreviousCpuMilliseconds.swap(m_CpuMilliseconds);
	m_CpuMilliseconds.clear();
}

// フレームの計測結果を記録.
void Profiler::EndFrame(float ResourceWaitMs, float FramePacingMs)
{
	const auto now = std::chrono::steady_clock::now();
	const float loop_span_ms = std::chrono::duration<float, std::milli>(now - m_PreviousFrameTime).count();
	PerfTrace& trace = GetPerfTrace();
	if (!trace.EnsureInit(now)) { return; }
	EndFrameTailGuard tail_guard(trace, now, trace.FrameOrdinal + 1u, loop_span_ms, m_PreviousFrameTime);
	if (trace.Samples >= kTraceMaxRows) { trace.Close(); return; }
	// CPUは今フレームの確定分だけ見る(無ければ-1).
	float cpu_update_ms = -1.0f;
	float cpu_draw_ms = -1.0f;
	for (const auto& pair : m_CpuMilliseconds) {
		if (pair.first == "CPU:Update") { cpu_update_ms = pair.second; }
		else if (pair.first == "CPU:Draw") { cpu_draw_ms = pair.second; }
	}
	// 区間集計は出力間引きより先に行う(全完了フレームを束ねる).
	++trace.FrameOrdinal;
	++trace.IntervalFrames;
	if (std::isfinite(loop_span_ms) && loop_span_ms >= 0.0f && loop_span_ms > trace.IntervalMaxLoopMs) {
		trace.IntervalMaxLoopMs = loop_span_ms;
		// Updateのピークとは別なので、その場で内訳を残す.
		trace.IntervalMaxLoopFrame = trace.FrameOrdinal;
		trace.IntervalMaxLoopResourceWaitMs = ResourceWaitMs;
		trace.IntervalMaxLoopPacingMs = FramePacingMs;
		trace.IntervalMaxLoopUpdateMs = cpu_update_ms;
		trace.IntervalMaxLoopDrawMs = cpu_draw_ms;
		trace.IntervalMaxLoopFrameIntervalMs = m_FrameIntervalMs;
		for (size_t i = 0; i < trace.IntervalMaxLoopStages.size(); ++i) {
			trace.IntervalMaxLoopStages[i] = m_TraceStages[i];
		}
		trace.IntervalMaxLoopPreparationThreadCycles = m_PreparationThreadCycles;
		trace.IntervalMaxLoopPreparationProcessFaults = m_PreparationProcessFaults;
	}
	if (std::isfinite(m_FrameIntervalMs) && m_FrameIntervalMs >= 0.0f && m_FrameIntervalMs > trace.IntervalMaxFrameIntervalMs) {
		trace.IntervalMaxFrameIntervalMs = m_FrameIntervalMs;
	}
	if (std::isfinite(cpu_update_ms) && cpu_update_ms >= 0.0f && cpu_update_ms > trace.IntervalPeakUpdateMs) {
		trace.IntervalPeakUpdateMs = cpu_update_ms;
		trace.IntervalPeakUpdateFrame = trace.FrameOrdinal;
		for (size_t i = 0; i < trace.IntervalPeakStages.size(); ++i) {
			trace.IntervalPeakStages[i] = m_TraceStages[i];
		}
		trace.IntervalPeakPreparationThreadCycles = m_PreparationThreadCycles;
		trace.IntervalPeakPreparationProcessFaults = m_PreparationProcessFaults;
	}
	if (trace.HasLastRow) {
		const double gap = std::chrono::duration<double>(now - trace.LastRowTime).count();
		if (gap < kTraceRowIntervalSec) { return; }
	}
	const double elapsed = std::chrono::duration<double>(now - trace.StartTime).count();
	if (!std::isfinite(elapsed) || !std::isfinite(loop_span_ms)) { return; }
	// GPUは完了済み1件だけ見る(同フレーム保証なし).
	float gpu_frame_ms = DirectX12::GpuTimingNotRecorded;
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (p_dx12 && p_dx12->IsGpuProfilingAvailable()) {
		if (m_HasTraceGpuSample) { gpu_frame_ms = m_TraceGpuMilliseconds; }
	}
	else {
		gpu_frame_ms = DirectX12::GpuTimingUnavailable;
	}
	float working_mib = -1.0f;
	float commit_mib = -1.0f;
	float avail_mib = -1.0f;
	const auto memory_start = std::chrono::steady_clock::now();
	QueryMemoryMiB(working_mib, commit_mib, avail_mib);
	const auto memory_end = std::chrono::steady_clock::now();
	tail_guard.SetMemoryMilliseconds(std::chrono::duration<double, std::milli>(memory_end - memory_start).count());
	char line[4096] = {};
	const int len = std::snprintf(line, sizeof(line),
		"%u,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.1f,%.1f,%.1f,%u,%.3f,%.3f,%.3f,%u,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%u,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%lld,%lld,%lld,%lld,%u,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%u,%u,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%u,%u,%u,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n",
		trace.Samples + 1u, elapsed, m_FrameIntervalMs, loop_span_ms,
		ResourceWaitMs, FramePacingMs, cpu_update_ms, cpu_draw_ms,
		gpu_frame_ms, working_mib, commit_mib, avail_mib,
		trace.IntervalFrames, trace.IntervalMaxLoopMs, trace.IntervalMaxFrameIntervalMs,
		trace.IntervalPeakUpdateMs, trace.IntervalPeakUpdateFrame,
		trace.IntervalPeakStages[0], trace.IntervalPeakStages[1], trace.IntervalPeakStages[2],
		trace.IntervalPeakStages[3], trace.IntervalPeakStages[4],
		trace.IntervalPeakStages[5], trace.IntervalPeakStages[6], trace.IntervalPeakStages[7],
		trace.IntervalMaxLoopFrame, trace.IntervalMaxLoopResourceWaitMs, trace.IntervalMaxLoopPacingMs,
		trace.IntervalMaxLoopUpdateMs, trace.IntervalMaxLoopDrawMs, trace.IntervalMaxLoopFrameIntervalMs,
		trace.IntervalPeakStages[8], trace.IntervalPeakStages[9], trace.IntervalPeakStages[10],
		trace.IntervalPeakStages[11], trace.IntervalPeakStages[12], trace.IntervalPeakStages[13],
		trace.IntervalPeakStages[14],
		trace.IntervalMaxLoopStages[0], trace.IntervalMaxLoopStages[1], trace.IntervalMaxLoopStages[2],
		trace.IntervalMaxLoopStages[3], trace.IntervalMaxLoopStages[4], trace.IntervalMaxLoopStages[5],
		trace.IntervalMaxLoopStages[6], trace.IntervalMaxLoopStages[7], trace.IntervalMaxLoopStages[8],
		trace.IntervalMaxLoopStages[9], trace.IntervalMaxLoopStages[10], trace.IntervalMaxLoopStages[11],
		trace.IntervalMaxLoopStages[12], trace.IntervalMaxLoopStages[13], trace.IntervalMaxLoopStages[14],
		trace.IntervalPeakStages[15], trace.IntervalPeakStages[16], trace.IntervalPeakStages[17],
		trace.IntervalMaxLoopStages[15], trace.IntervalMaxLoopStages[16], trace.IntervalMaxLoopStages[17],
		trace.IntervalPeakStages[18], trace.IntervalPeakStages[19], trace.IntervalPeakStages[20],
		trace.IntervalMaxLoopStages[18], trace.IntervalMaxLoopStages[19], trace.IntervalMaxLoopStages[20],
		trace.IntervalPeakPreparationThreadCycles, trace.IntervalPeakPreparationProcessFaults,
		trace.IntervalMaxLoopPreparationThreadCycles, trace.IntervalMaxLoopPreparationProcessFaults,
		trace.IntervalTailPeak.Frame, trace.IntervalTailPeak.TotalMs, trace.IntervalTailPeak.SelfMs,
		trace.IntervalTailPeak.MemoryMs, trace.IntervalTailPeak.WriteMs, trace.IntervalTailPeak.GapMs,
		trace.IntervalTailPeak.LoopMs, trace.IntervalTailPeak.IntervalMs, trace.IntervalTailPeak.WroteRow,
		trace.IntervalWritePeak.Frame, trace.IntervalWritePeak.TotalMs, trace.IntervalWritePeak.SelfMs,
		trace.IntervalWritePeak.MemoryMs, trace.IntervalWritePeak.WriteMs, trace.IntervalWritePeak.GapMs,
		trace.IntervalWritePeak.LoopMs, trace.IntervalWritePeak.IntervalMs, trace.IntervalWritePeak.WroteRow,
		trace.IntervalTailPairs, trace.IntervalWritePairs,
		trace.IntervalPeakStages[static_cast<size_t>(Profiler::eTraceStage::InputKeyboard)],
		trace.IntervalPeakStages[static_cast<size_t>(Profiler::eTraceStage::InputMouse)],
		trace.IntervalPeakStages[static_cast<size_t>(Profiler::eTraceStage::InputControllers)],
		trace.IntervalMaxLoopStages[static_cast<size_t>(Profiler::eTraceStage::InputKeyboard)],
		trace.IntervalMaxLoopStages[static_cast<size_t>(Profiler::eTraceStage::InputMouse)],
		trace.IntervalMaxLoopStages[static_cast<size_t>(Profiler::eTraceStage::InputControllers)]);
	if (len <= 0 || static_cast<size_t>(len) >= sizeof(line)) { return; }
	DWORD written = 0;
	const auto write_start = std::chrono::steady_clock::now();
	const BOOL write_ok = ::WriteFile(trace.File, line, static_cast<DWORD>(len), &written, nullptr);
	const auto write_end = std::chrono::steady_clock::now();
	if (!write_ok || written != static_cast<DWORD>(len)) {
		trace.WarnOnce(L"SENZAN_PERF_TRACE: row write failed.\n");
		trace.Close();
		return;
	}
	tail_guard.SetRowWriteMilliseconds(std::chrono::duration<double, std::milli>(write_end - write_start).count());
	++trace.Samples;
	trace.LastRowTime = now;
	trace.HasLastRow = true;
	trace.IntervalFrames = 0;
	trace.IntervalMaxLoopMs = -1.0f;
	trace.IntervalMaxFrameIntervalMs = -1.0f;
	trace.IntervalMaxLoopFrame = 0;
	trace.IntervalMaxLoopResourceWaitMs = -1.0f;
	trace.IntervalMaxLoopPacingMs = -1.0f;
	trace.IntervalMaxLoopUpdateMs = -1.0f;
	trace.IntervalMaxLoopDrawMs = -1.0f;
	trace.IntervalMaxLoopFrameIntervalMs = -1.0f;
	trace.IntervalPeakUpdateMs = -1.0f;
	trace.IntervalPeakUpdateFrame = 0;
	trace.IntervalPeakStages.fill(-1.0f);
	trace.IntervalMaxLoopStages.fill(-1.0f);
	trace.IntervalPeakPreparationThreadCycles = -1;
	trace.IntervalPeakPreparationProcessFaults = -1;
	trace.IntervalMaxLoopPreparationThreadCycles = -1;
	trace.IntervalMaxLoopPreparationProcessFaults = -1;
	trace.ResetTailInterval();
	if (trace.Samples >= kTraceMaxRows) { trace.Close(); }
}

// CPU計測結果を記録.
void Profiler::RecordCpuMilliseconds(const char* pLabel, float Milliseconds)
{
	if (!pLabel) { return; }
	m_CpuMilliseconds[pLabel] = Milliseconds;
}

// トレースの有効状態を取得.
bool Profiler::IsTraceEnabled() const noexcept
{
	return GetPerfTrace().Enabled;
}

// 区間の計測結果を加算.
void Profiler::RecordTraceStage(eTraceStage Stage, float Milliseconds) noexcept
{
	const int index = static_cast<int>(Stage);
	if (index < 0 || index >= static_cast<int>(eTraceStage::Count)) { return; }
	if (!std::isfinite(Milliseconds) || Milliseconds < 0.0f) { return; }
	float& slot = m_TraceStages[static_cast<size_t>(index)];
	const float accumulated = slot < 0.0f ? Milliseconds : slot + Milliseconds;
	if (std::isfinite(accumulated)) { slot = accumulated; }
}

// GPU区間の開始時刻を記録.
void Profiler::GpuBegin(const char* pLabel)
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!pLabel || !p_dx12 || !p_dx12->IsGpuProfilingAvailable()) { return; }

	auto& table = GpuSlotTable();
	const auto it = table.find(pLabel);
	UINT start_index = 0;
	if (it != table.end())
	{
		start_index = it->second * 2u;
	}
	else
	{
		auto& scopes = GpuScopes();
		if (scopes.size() >= kMaxGpuPairs) { return; } // スロット使い切り.
		// 開始・終了の2つを1組として割り当てる.
		start_index = static_cast<UINT>(scopes.size()) * 2u;
		table.emplace(pLabel, static_cast<UINT>(scopes.size()));
		scopes.push_back({ pLabel, start_index, start_index + 1 });
	}

	// EndDraw後は投入直後のフェンスを指すため、上書き前に完了済みの枠を読む.
	if (GetPerfTrace().Enabled && std::strcmp(pLabel, "GPU:Frame") == 0)
	{
		m_TraceGpuMilliseconds = p_dx12->ReadGpuMilliseconds(start_index, start_index + 1u);
		m_HasTraceGpuSample = true;
	}
	p_dx12->WriteGpuTimestamp(start_index);
}

// GPU区間の終了時刻を記録.
void Profiler::GpuEnd(const char* pLabel)
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!pLabel || !p_dx12 || !p_dx12->IsGpuProfilingAvailable()) { return; }

	const auto& table = GpuSlotTable();
	const auto it = table.find(pLabel);
	if (it == table.end()) { return; }

	p_dx12->WriteGpuTimestamp(it->second * 2u + 1u);
}

// 計測結果を表示.
void Profiler::DrawImGui()
{
	if (!m_bOpen) { return; }

	// 表示だけ間引く(計測自体は毎フレーム継続する).
	if (m_DisplayRefreshTimer >= DISPLAY_REFRESH_INTERVAL && m_DisplayFrameCount > 0)
	{
		m_DisplayFps = static_cast<float>(m_DisplayFrameCount) / m_DisplayRefreshTimer;
		m_DisplayDeltaMs = m_DisplayRefreshTimer * 1000.0f / static_cast<float>(m_DisplayFrameCount);
		m_DisplayRefreshTimer = 0.0f;
		m_DisplayFrameCount = 0;
		m_DisplayCpuMilliseconds = m_PreviousCpuMilliseconds;
		m_DisplayGpuMilliseconds.clear();
		DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
		if (p_dx12 && p_dx12->IsGpuProfilingAvailable())
		{
			for (const GpuScope& scope : GpuScopes())
			{
				m_DisplayGpuMilliseconds[scope.Label] =
					p_dx12->ReadGpuMilliseconds(scope.StartIndex, scope.EndIndex);
			}
		}
	}

	const ImGuiStyle& style = ImGui::GetStyle();
	const float fps_text_width = ImGui::CalcTextSize("FPS: 999.9 | Frame: 999.99 ms").x;
	const float row_text_width = ImGui::CalcTextSize("Characters     999.999 ms").x;
	const float min_width = (std::max)(fps_text_width, row_text_width) + style.WindowPadding.x * 2.0f + style.ScrollbarSize;
	ImGui::SetNextWindowSizeConstraints(ImVec2(min_width, 0.0f), ImVec2((std::numeric_limits<float>::max)(), (std::numeric_limits<float>::max)()));

	if (!ImGui::Begin("Profiler", &m_bOpen)) { ImGui::End(); return; }

	// FPS・デルタタイム(旧DebugHudから統合. 常時表示のため折り畳み不要).
	if (m_DisplayFps > 0.0f) {
		ImGui::Text("FPS: %.1f | Frame: %.2f ms", m_DisplayFps, m_DisplayDeltaMs);
	}
	else {
		ImGui::TextWrapped("%s", IMGUI_JP("FPS / Frame: 実時間のサンプル待ち"));
	}
	ImGui::Separator();

	if (ImGui::CollapsingHeader("CPU", ImGuiTreeNodeFlags_DefaultOpen))
	{
		for (const auto& [label, ms] : m_DisplayCpuMilliseconds)
		{
			ImGui::Text("%-12s %7.3f ms", label.rfind("CPU:", 0) == 0 ? label.c_str() + 4 : label.c_str(), ms);
		}
	}

	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (p_dx12 && ImGui::CollapsingHeader("Texture cache")) {
		const auto stats = p_dx12->GetTextureCacheStats();
		ImGui::Text("Cached: %llu | %.2f MiB", static_cast<unsigned long long>(stats.CachedTextures),
			static_cast<double>(stats.CachedAllocationBytes) / (1024.0 * 1024.0));
		ImGui::Text("Uploads: %llu | Hits: %llu", static_cast<unsigned long long>(stats.Uploads),
			static_cast<unsigned long long>(stats.Hits));
		ImGui::Text("Failed: %llu | Clears: %llu", static_cast<unsigned long long>(stats.Failures),
			static_cast<unsigned long long>(stats.Clears));
		ImGui::TextWrapped("Cache allocation only; excludes external owners and driver residency.");
	}
	if (ImGui::CollapsingHeader("GPU", ImGuiTreeNodeFlags_DefaultOpen))
	{
		if (!p_dx12 || !p_dx12->IsGpuProfilingAvailable()) {
			ImGui::TextWrapped("%s", IMGUI_JP("GPU計測を利用できません(初期化・周波数取得失敗)"));
		}
		else if (m_DisplayGpuMilliseconds.empty()) {
			ImGui::TextWrapped("%s", IMGUI_JP("GPU: 完了フレーム待ち"));
		}
		for (const auto& [label, gpu_ms] : m_DisplayGpuMilliseconds)
		{
			if (std::isfinite(gpu_ms) && gpu_ms >= 0.0f) {
				ImGui::Text("%-12s %7.3f ms", label.rfind("GPU:", 0) == 0 ? label.c_str() + 4 : label.c_str(), gpu_ms);
			}
			else {
				const char* p_status = IMGUI_JP("取得失敗(タイムスタンプ不正)");
				if (gpu_ms == DirectX12::GpuTimingPending) { p_status = IMGUI_JP("完了フレーム待ち"); }
				else if (gpu_ms == DirectX12::GpuTimingNotRecorded) { p_status = IMGUI_JP("未計測(このフレームでは未実行)"); }
				else if (gpu_ms == DirectX12::GpuTimingUnavailable) { p_status = IMGUI_JP("GPU計測を利用できません"); }
				ImGui::TextWrapped("%s: %s", label.c_str(), p_status);
			}
		}
	}

	ImGui::End();
}

// ===== ScopedTimer =====
Profiler::ScopedTimer::ScopedTimer(const char* pLabel)
	: m_pLabel { pLabel }
	, m_Start  { std::chrono::steady_clock::now() }
{
}

Profiler::ScopedTimer::~ScopedTimer()
{
	const auto end = std::chrono::steady_clock::now();
	const float milliseconds = std::chrono::duration<float, std::milli>(end - m_Start).count();
	Instance().RecordCpuMilliseconds(m_pLabel, milliseconds);
}

Profiler::TraceScope::TraceScope(eTraceStage Stage) noexcept
	: m_Stage{ Stage }
	, m_Start{}
	, m_Active{ false }
	, m_PreparationStartCycles{ 0 }
	, m_PreparationStartFaults{ 0 }
	, m_HasPreparationCycles{ false }
	, m_HasPreparationFaults{ false }
{
	if (!Instance().IsTraceEnabled()) { return; }
	m_Start = std::chrono::steady_clock::now();
	m_Active = true;
	if (m_Stage == eTraceStage::FramePreparation) {
		m_HasPreparationCycles = ::QueryThreadCycleTime(::GetCurrentThread(), &m_PreparationStartCycles) != FALSE;
		PROCESS_MEMORY_COUNTERS counters = {};
		counters.cb = sizeof(counters);
		if (::GetProcessMemoryInfo(::GetCurrentProcess(), &counters, sizeof(counters))) {
			m_PreparationStartFaults = counters.PageFaultCount;
			m_HasPreparationFaults = true;
		}
	}
}

Profiler::TraceScope::~TraceScope() noexcept
{
	if (!m_Active) { return; }
	if (m_Stage == eTraceStage::FramePreparation) {
		Profiler& profiler = Instance();
		profiler.m_PreparationThreadCycles = -1;
		profiler.m_PreparationProcessFaults = -1;
		// 開始が取れたカウンタだけ終了を取る(失敗・逆行は-1のまま).
		if (m_HasPreparationCycles) {
			unsigned long long cycles_end = 0;
			if (::QueryThreadCycleTime(::GetCurrentThread(), &cycles_end) && cycles_end >= m_PreparationStartCycles) {
				const unsigned long long delta = cycles_end - m_PreparationStartCycles;
				if (delta <= static_cast<unsigned long long>((std::numeric_limits<long long>::max)())) {
					profiler.m_PreparationThreadCycles = static_cast<long long>(delta);
				}
			}
		}
		if (m_HasPreparationFaults) {
			PROCESS_MEMORY_COUNTERS counters = {};
			counters.cb = sizeof(counters);
			if (::GetProcessMemoryInfo(::GetCurrentProcess(), &counters, sizeof(counters)) && counters.PageFaultCount >= m_PreparationStartFaults) {
				profiler.m_PreparationProcessFaults = static_cast<long long>(counters.PageFaultCount - m_PreparationStartFaults);
			}
		}
	}
	const auto end = std::chrono::steady_clock::now();
	const float milliseconds = std::chrono::duration<float, std::milli>(end - m_Start).count();
	Instance().RecordTraceStage(m_Stage, milliseconds);
}
