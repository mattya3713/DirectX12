#include "DirectX12.h"

#include "10_Ggraphic/20_Render/Compute/AsyncComputeDemo.h"
#include "10_Ggraphic/30_Asset/Texture/CpuTextureData.h"
#include "99_Utility/String/FilePath/FilePath.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "10_Ggraphic/20_Render/Rewind/FrameRewind.h"

#include "99_Utility/Profiling/Profiler.h"

#include <cstring>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <stdexcept>

namespace
{
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/11.
	* @brief     : 同期アップロードのフェンスと待機イベントを保持する.
	**********************************************************************************/
	class UploadCompletion final
	{
	public:
		static constexpr UINT64 TARGET_VALUE = 1;

		explicit UploadCompletion(ID3D12Device& Device)
			: m_Fence {}
			, m_Event { nullptr }
		{
			MyAssert::IsFailed(_T("アップロード用フェンスの生成"),
				&ID3D12Device::CreateFence, &Device, 0, D3D12_FENCE_FLAG_NONE,
				IID_PPV_ARGS(m_Fence.ReleaseAndGetAddressOf()));

			m_Event = CreateEvent(nullptr, FALSE, FALSE, nullptr);
			if (m_Event == nullptr) {
				const DWORD error = GetLastError();
				MyAssert::IsFailed(_T("アップロード用待機イベントの生成"),
					[error]() -> HRESULT { return error != ERROR_SUCCESS ? HRESULT_FROM_WIN32(error) : E_FAIL; });
			}
		}

		~UploadCompletion() { CloseHandle(m_Event); }
		UploadCompletion(const UploadCompletion&) = delete;
		UploadCompletion& operator=(const UploadCompletion&) = delete;

		/**********************************************************
		* @brief     : アップロードをキューへ送信する.
		* @param[in] : Queue       実行キュー.
		* @param[in] : CommandList 記録済みのコマンドリスト.
		**********************************************************/
		void Submit(ID3D12CommandQueue& Queue, ID3D12CommandList& CommandList) const noexcept
		{
			ID3D12CommandList* command_lists[] = { &CommandList };
			Queue.ExecuteCommandLists(_countof(command_lists), command_lists);
			if (FAILED(Queue.Signal(m_Fence.Get(), TARGET_VALUE))) {
				// 送信済みの資源を解放せずに終了する.
				OutputDebugStringA("UploadCompletion: queue Signal failed.\n");
				std::terminate();
			}
		}

		ID3D12Fence* GetFence() const noexcept { return m_Fence.Get(); }
		HANDLE GetEvent() const noexcept { return m_Event; }

	private:
		MyComPtr<ID3D12Fence> m_Fence; // コピー完了を示すフェンス.
		HANDLE m_Event;               // フェンス待機用のイベント.
	};
}

#if _DEBUG
#include "CookedTextureCache.h"
#endif

#if _DEBUG
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>

namespace {
std::atomic<unsigned long long> s_TextureLoadIndex{ 0 };

void AppendTextureLoadTrace(
	const char* p_path,
	unsigned long long load_index,
	double total_ms,
	double decode_ms,
	double prepare_ms,
	double submit_ms,
	double wait_ms,
	double finalize_ms,
	unsigned long long width,
	unsigned long long height,
	unsigned long long array_size,
	unsigned long long mip_levels,
	unsigned long long decoded_bytes,
	unsigned long long upload_bytes,
	unsigned long long cooked_cache_hit,
	double default_alloc_ms,
	double footprints_ms,
	double upload_alloc_ms,
	double command_setup_ms,
	double update_subresources_ms,
	double barrier_close_ms) noexcept
{
	const auto warn_once = []() noexcept {
		static std::atomic_flag warned = ATOMIC_FLAG_INIT;
		if (!warned.test_and_set(std::memory_order_relaxed)) {
			::OutputDebugStringA("Texture load trace write failed.\n");
		}
	};
	try {
		bool needs_header = true;
		{
			std::ifstream probe(p_path, std::ios::binary);
			if (probe) {
				probe.seekg(0, std::ios::end);
				if (probe.tellg() > 0) {
					needs_header = false;
				}
			}
		}
		std::ofstream out(p_path, std::ios::out | std::ios::app | std::ios::binary);
		if (!out) {
			warn_once();
			return;
		}
		out.imbue(std::locale::classic());
		if (needs_header) {
			out << "load_index,total_ms,decode_ms,prepare_ms,submit_ms,wait_ms,finalize_ms,width,height,array_size,mip_levels,decoded_bytes,upload_bytes,cooked_cache_hit,default_alloc_ms,footprints_ms,upload_alloc_ms,command_setup_ms,update_subresources_ms,barrier_close_ms\n";
		}
		out << load_index << ','
			<< std::fixed << std::setprecision(3)
			<< total_ms << ',' << decode_ms << ',' << prepare_ms << ',' << submit_ms << ',' << wait_ms << ',' << finalize_ms
			<< std::defaultfloat
			<< ',' << width << ',' << height << ',' << array_size << ',' << mip_levels << ',' << decoded_bytes << ',' << upload_bytes << ',' << (cooked_cache_hit ? 1 : 0)
			<< std::fixed << std::setprecision(3)
			<< ',' << default_alloc_ms << ',' << footprints_ms << ',' << upload_alloc_ms << ',' << command_setup_ms << ',' << update_subresources_ms << ',' << barrier_close_ms << '\n';
		out.flush();
		out.close();
		if (!out) {
			warn_once();
		}
	}
	catch (...) {
		warn_once();
	}
}

// 描画スレッド専用.
class PresentWaitTrace final {
public:
	PresentWaitTrace() noexcept
		: m_File{ INVALID_HANDLE_VALUE }
		, m_NextIndex{ 0 }
		, m_RowCount{ 0 }
		, m_RowLimit{ 2400 }
		, m_Frequency{}
		, m_Enabled{ false }
		, m_Warned{ false } {
		try {
			char path[1024] = {};
			const DWORD len = ::GetEnvironmentVariableA("SENZAN_PRESENT_WAIT_TRACE", path, sizeof(path));
			if (len == 0 || len >= sizeof(path)) { return; }
			// 通常の観測では記録量を増やさない.
			char limit[4] = {};
			const DWORD limit_len = ::GetEnvironmentVariableA("SENZAN_PRESENT_WAIT_TRACE_LONG", limit, sizeof(limit));
			if (limit_len >= sizeof(limit)) { WarnOnce("Present wait trace row limit is too long; trace disabled.\n"); return; }
			if (limit_len != 0 && std::strcmp(limit, "0") != 0) {
				if (std::strcmp(limit, "1") == 0) { m_RowLimit = 24000; }
				else { WarnOnce("Present wait trace row limit is invalid; trace disabled.\n"); return; }
			}
			// 行ごとの時計読みを増やさないため、周波数はここで1度だけ取る.
			if (!::QueryPerformanceFrequency(&m_Frequency) || m_Frequency.QuadPart <= 0) {
				WarnOnce("Present wait trace frequency query failed; trace disabled.\n");
				return;
			}
			HANDLE file = ::CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (file == INVALID_HANDLE_VALUE) { WarnOnce(); return; }
			const char header[] = "event_index,event,slot,elapsed_ms,target_fence,completed_before,completed_after,present_hr,signal_hr,qpc_begin,qpc_end,qpc_frequency,qpc_valid\n";
			DWORD written = 0;
			if (!::WriteFile(file, header, sizeof(header) - 1, &written, nullptr) || written != sizeof(header) - 1) {
				::CloseHandle(file);
				WarnOnce();
				return;
			}
			m_File = file;
			m_Enabled = true;
		}
		catch (...) {
			WarnOnce();
		}
	}

	~PresentWaitTrace() noexcept {
		if (m_File != INVALID_HANDLE_VALUE) { ::CloseHandle(m_File); }
	}
	PresentWaitTrace(const PresentWaitTrace&) = delete;
	PresentWaitTrace& operator=(const PresentWaitTrace&) = delete;
	PresentWaitTrace(PresentWaitTrace&&) = delete;
	PresentWaitTrace& operator=(PresentWaitTrace&&) = delete;

	bool IsEnabled() const noexcept { return m_Enabled; }

	void Append(const char* event, unsigned long long slot, double elapsed_ms, unsigned long long target, unsigned long long before, unsigned long long after, long long present_hr, long long signal_hr,
		long long qpc_begin = 0, long long qpc_end = 0) noexcept {
		try {
			if (!m_Enabled) { return; }
			if (m_RowCount >= m_RowLimit) { Close(); return; }
			if (event == nullptr) { return; }
			double ms = elapsed_ms;
			if (!std::isfinite(ms) || ms < 0.0) { ms = 0.0; }
			// ticksが無い行はqpc_valid=0のままにして、推測値は書かない.
			const unsigned long long qpc_valid = (qpc_begin > 0 && qpc_end > 0 && qpc_end >= qpc_begin && m_Frequency.QuadPart > 0) ? 1 : 0;
			std::ostringstream line;
			line.imbue(std::locale::classic());
			line << m_NextIndex << ',' << event << ',' << slot << ',' << std::fixed << std::setprecision(3)
				<< ms << ',' << target << ',' << before << ',' << after << ',' << present_hr << ',' << signal_hr
				<< ',' << qpc_begin << ',' << qpc_end << ',' << static_cast<long long>(m_Frequency.QuadPart) << ',' << qpc_valid << '\n';
			const std::string text = line.str();
			if (!line || text.empty() || text.size() >= 512) { WarnOnce(); Close(); return; }
			DWORD written = 0;
			if (!::WriteFile(m_File, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) || written != static_cast<DWORD>(text.size())) {
				WarnOnce();
				Close();
				return;
			}
			++m_RowCount;
			++m_NextIndex;
			if (m_RowCount >= m_RowLimit) { Close(); }
		}
		catch (...) {
			WarnOnce();
			Close();
		}
	}

private:
	void WarnOnce(const char* message = "Present wait trace write failed.\n") noexcept {
		if (!m_Warned) {
			m_Warned = true;
			::OutputDebugStringA(message);
		}
	}

	void Close() noexcept {
		if (m_File != INVALID_HANDLE_VALUE) { ::CloseHandle(m_File); m_File = INVALID_HANDLE_VALUE; }
		m_Enabled = false;
	}

	HANDLE m_File;
	unsigned long long m_NextIndex;
	unsigned long long m_RowCount;
	unsigned long long m_RowLimit;
	LARGE_INTEGER m_Frequency;
	bool m_Enabled;
	bool m_Warned;
};

PresentWaitTrace& GetPresentWaitTrace() {
	static PresentWaitTrace s_Trace;
	return s_Trace;
}

// 描画スレッド専用. 登録API/イベント待機/CPU復帰遅延の内訳を整数だけで残す.
class FenceWaitDetailTrace final {
public:
	static constexpr unsigned long long kRowLimit = 12000;

	FenceWaitDetailTrace() noexcept
		: m_File{ INVALID_HANDLE_VALUE }
		, m_Frequency{}
		, m_CycleBegin{ 0 }
		, m_NextIndex{ 0 }
		, m_RowCount{ 0 }
		, m_Enabled{ false }
		, m_CycleActive{ false }
		, m_Warned{ false } {
		try {
			char path[1024] = {};
			const DWORD len = ::GetEnvironmentVariableA("SENZAN_FENCE_WAIT_DETAIL_TRACE", path, sizeof(path));
			if (len == 0 || len >= sizeof(path)) { return; }
			if (!::QueryPerformanceFrequency(&m_Frequency) || m_Frequency.QuadPart <= 0) { return; }
			// 既存ファイルは上書きしない(試行ごとに別ファイルとして残す).
			HANDLE file = ::CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (file == INVALID_HANDLE_VALUE) { WarnOnce(); return; }
			const char header[] = "event_index,target_fence,register_begin_tick,register_end_tick,wait_end_tick,qpc_frequency,thread_cycles,cycles_valid,wait_calls,wait_result,register_hr\n";
			DWORD written = 0;
			if (!::WriteFile(file, header, sizeof(header) - 1, &written, nullptr) || written != sizeof(header) - 1) {
				::CloseHandle(file);
				WarnOnce();
				return;
			}
			m_File = file;
			m_Enabled = true;
		}
		catch (...) {
			WarnOnce();
		}
	}

	~FenceWaitDetailTrace() noexcept {
		if (m_File != INVALID_HANDLE_VALUE) { ::CloseHandle(m_File); }
	}
	FenceWaitDetailTrace(const FenceWaitDetailTrace&) = delete;
	FenceWaitDetailTrace& operator=(const FenceWaitDetailTrace&) = delete;
	FenceWaitDetailTrace(FenceWaitDetailTrace&&) = delete;
	FenceWaitDetailTrace& operator=(FenceWaitDetailTrace&&) = delete;

	bool IsEnabled() const noexcept { return m_Enabled; }

	// 登録APIの直前に1度だけ呼ぶ. 無効時はどの時計も読まない.
	long long BeginRegister() noexcept {
		if (!m_Enabled) { return 0; }
		ULONG64 cycles = 0;
		m_CycleActive = ::QueryThreadCycleTime(::GetCurrentThread(), &cycles) != FALSE;
		m_CycleBegin = m_CycleActive ? cycles : 0;
		LARGE_INTEGER now = {};
		if (!::QueryPerformanceCounter(&now)) { return 0; }
		return now.QuadPart;
	}

	long long EndRegister() noexcept {
		if (!m_Enabled) { return 0; }
		LARGE_INTEGER now = {};
		if (!::QueryPerformanceCounter(&now)) { return 0; }
		return now.QuadPart;
	}

	// 全待機が終わってから1度だけ呼ぶ. ここで待機終了の時計を取り、1行書く.
	void Record(unsigned long long target, long long register_begin_tick, long long register_end_tick,
		unsigned long long wait_calls, long long wait_result, long long register_hr) noexcept {
		try {
			if (!m_Enabled) { return; }
			if (m_RowCount >= kRowLimit) { Close(); return; }
			LARGE_INTEGER wait_end = {};
			if (!::QueryPerformanceCounter(&wait_end)) { WarnOnce("Fence wait detail clock failed.\n"); Close(); return; }

			ULONG64 cycles = 0;
			const bool cycle_end_ok = ::QueryThreadCycleTime(::GetCurrentThread(), &cycles) != FALSE;
			unsigned long long cycles_valid = 0;
			unsigned long long thread_cycles = 0;
			if (m_CycleActive && cycle_end_ok && cycles >= m_CycleBegin) {
				cycles_valid = 1;
				thread_cycles = static_cast<unsigned long long>(cycles - m_CycleBegin);
			}

			// 時系列が崩れたticksは書かない(壊れた行で内訳を誤読しないため).
			if (register_begin_tick <= 0 || register_end_tick < register_begin_tick || wait_end.QuadPart < register_end_tick) {
				WarnOnce("Fence wait detail clock invalid.\n");
				Close();
				return;
			}

			char line[256] = {};
			const int length = snprintf(line, sizeof(line), "%llu,%llu,%lld,%lld,%lld,%lld,%llu,%llu,%llu,%lld,%lld\n",
				m_NextIndex, target, register_begin_tick, register_end_tick, wait_end.QuadPart,
				static_cast<long long>(m_Frequency.QuadPart), thread_cycles, cycles_valid, wait_calls, wait_result, register_hr);
			if (length <= 0 || static_cast<std::size_t>(length) >= sizeof(line)) { WarnOnce(); Close(); return; }
			DWORD written = 0;
			if (!::WriteFile(m_File, line, static_cast<DWORD>(length), &written, nullptr) || written != static_cast<DWORD>(length)) {
				WarnOnce();
				Close();
				return;
			}
			++m_RowCount;
			++m_NextIndex;
			if (m_RowCount >= kRowLimit) { Close(); }
		}
		catch (...) {
			WarnOnce();
			Close();
		}
	}

private:
	void WarnOnce(const char* message = "Fence wait detail trace write failed.\n") noexcept {
		if (!m_Warned) {
			m_Warned = true;
			::OutputDebugStringA(message);
		}
	}

	void Close() noexcept {
		if (m_File != INVALID_HANDLE_VALUE) { ::CloseHandle(m_File); m_File = INVALID_HANDLE_VALUE; }
		m_Enabled = false;
	}

	HANDLE m_File;
	LARGE_INTEGER m_Frequency;
	ULONG64 m_CycleBegin;
	unsigned long long m_NextIndex;
	unsigned long long m_RowCount;
	bool m_Enabled;
	bool m_CycleActive;
	bool m_Warned;
};

FenceWaitDetailTrace& GetFenceWaitDetailTrace() {
	static FenceWaitDetailTrace s_Trace;
	return s_Trace;
}

// GPUクロックはアイドル中に止まり得るため、記録した比を固定値として扱わない.
class GpuClockCorrelationTrace final {
public:
	static constexpr unsigned long long kRowLimit = 12000;
	static constexpr unsigned int kSlotCount = 2; // FrameBufferCountと同じ.

	GpuClockCorrelationTrace() noexcept
		: m_File{ INVALID_HANDLE_VALUE }
		, m_QpcFrequency{}
		, m_NextIndex{ 0 }
		, m_RowCount{ 0 }
		, m_Enabled{ false }
		, m_Warned{ false } {
		try {
			wchar_t path[512] = {};
			const DWORD len = ::GetEnvironmentVariableW(L"SENZAN_GPU_CLOCK_CORRELATION_TRACE", path, 512);
			if (len == 0 || len >= 512) { return; }
			if (!::QueryPerformanceFrequency(&m_QpcFrequency) || m_QpcFrequency.QuadPart <= 0) { return; }
			HANDLE file = ::CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (file == INVALID_HANDLE_VALUE) { WarnOnce("GPU clock correlation trace open failed.\n"); return; }
			const char header[] = "event_index,slot,frame_fence,completed_fence,start_index,end_index,gpu_start_tick,gpu_end_tick,gpu_frequency,calibration_gpu_tick,calibration_cpu_tick,calibration_qpc_begin,calibration_qpc_end,qpc_frequency,calibration_hr,calibration_valid\n";
			DWORD written = 0;
			if (!::WriteFile(file, header, sizeof(header) - 1, &written, nullptr) || written != sizeof(header) - 1) {
				::CloseHandle(file);
				WarnOnce();
				return;
			}
			m_File = file;
			m_Enabled = true;
		}
		catch (...) {
			WarnOnce();
		}
	}

	~GpuClockCorrelationTrace() noexcept {
		if (m_File != INVALID_HANDLE_VALUE) { ::CloseHandle(m_File); }
	}
	GpuClockCorrelationTrace(const GpuClockCorrelationTrace&) = delete;
	GpuClockCorrelationTrace& operator=(const GpuClockCorrelationTrace&) = delete;
	GpuClockCorrelationTrace(GpuClockCorrelationTrace&&) = delete;
	GpuClockCorrelationTrace& operator=(GpuClockCorrelationTrace&&) = delete;

	bool IsEnabled() const noexcept { return m_Enabled; }

	void Record(ID3D12CommandQueue* p_queue, unsigned int slot, unsigned long long frame_fence, unsigned long long completed_fence,
		unsigned int start_index, unsigned int end_index, unsigned long long gpu_start, unsigned long long gpu_end,
		unsigned long long gpu_frequency) noexcept {
		try {
			if (!m_Enabled) { return; }
			if (m_RowCount >= kRowLimit) { Close(); return; }
			if (p_queue == nullptr || gpu_frequency == 0 || slot >= kSlotCount || start_index >= 16 || end_index >= 16 || start_index == end_index) { WarnOnce("GPU clock correlation invalid sample.\n"); Close(); return; }
			SlotState& slot_state = m_Slots[slot];
			if (slot_state.Fence != frame_fence) {
				slot_state = SlotState{};
				slot_state.Fence = frame_fence;
			}
			if (slot_state.EmittedPairs[start_index][end_index]) { return; }

			if (slot_state.Calibrated == 0) {
				LARGE_INTEGER qpc_begin = {};
				if (!::QueryPerformanceCounter(&qpc_begin)) { WarnOnce("GPU clock correlation QPC failed.\n"); Close(); return; }
				UINT64 gpu_clock = 0;
				UINT64 cpu_clock = 0;
				const HRESULT hr = p_queue->GetClockCalibration(&gpu_clock, &cpu_clock);
				LARGE_INTEGER qpc_end = {};
				if (!::QueryPerformanceCounter(&qpc_end)) { WarnOnce("GPU clock correlation QPC failed.\n"); Close(); return; }
				if (qpc_begin.QuadPart < 0 || qpc_end.QuadPart < qpc_begin.QuadPart) { WarnOnce("GPU clock correlation QPC reversed.\n"); Close(); return; }
				slot_state.Calibrated = 1;
				slot_state.QpcBegin = qpc_begin.QuadPart;
				slot_state.QpcEnd = qpc_end.QuadPart;
				slot_state.Hr = static_cast<long>(hr);
				if (SUCCEEDED(hr)) {
					slot_state.Valid = 1;
					slot_state.GpuClock = static_cast<unsigned long long>(gpu_clock);
					slot_state.CpuClock = static_cast<unsigned long long>(cpu_clock);
				}
			}

			char line[512] = {};
			const int length = snprintf(line, sizeof(line), "%llu,%u,%llu,%llu,%u,%u,%llu,%llu,%llu,%llu,%llu,%lld,%lld,%lld,%ld,%u\n",
				m_NextIndex, slot, frame_fence, completed_fence, start_index, end_index, gpu_start, gpu_end, gpu_frequency,
				slot_state.GpuClock, slot_state.CpuClock, slot_state.QpcBegin, slot_state.QpcEnd,
				static_cast<long long>(m_QpcFrequency.QuadPart), slot_state.Hr, slot_state.Valid);
			if (length <= 0 || static_cast<std::size_t>(length) >= sizeof(line)) { WarnOnce(); Close(); return; }
			DWORD written = 0;
			if (!::WriteFile(m_File, line, static_cast<DWORD>(length), &written, nullptr) || written != static_cast<DWORD>(length)) {
				WarnOnce();
				Close();
				return;
			}
			slot_state.EmittedPairs[start_index][end_index] = true;
			++m_RowCount;
			++m_NextIndex;
			if (m_RowCount >= kRowLimit) { Close(); }
		}
		catch (...) {
			WarnOnce();
			Close();
		}
	}

private:
	struct SlotState {
		unsigned long long Fence = 0;
		bool EmittedPairs[16][16] {};
		unsigned int Calibrated = 0;
		unsigned int Valid = 0;
		long Hr = 0;
		unsigned long long GpuClock = 0;
		unsigned long long CpuClock = 0;
		long long QpcBegin = 0;
		long long QpcEnd = 0;
	};

	void WarnOnce(const char* p_message = "GPU clock correlation trace write failed.\n") noexcept {
		if (!m_Warned) {
			m_Warned = true;
			::OutputDebugStringA(p_message);
		}
	}

	void Close() noexcept {
		if (m_File != INVALID_HANDLE_VALUE) { ::CloseHandle(m_File); m_File = INVALID_HANDLE_VALUE; }
		m_Enabled = false;
	}

	HANDLE m_File;
	LARGE_INTEGER m_QpcFrequency;
	SlotState m_Slots[2];
	unsigned long long m_NextIndex;
	unsigned long long m_RowCount;
	bool m_Enabled;
	bool m_Warned;
};

GpuClockCorrelationTrace& GetGpuClockCorrelationTrace() {
	static GpuClockCorrelationTrace s_Trace;
	return s_Trace;
}
} // namespace
#endif

#if _DEBUG
namespace {

// 計測データは終了まで保持し、フレーム中の書き込みを避ける.
class ComputeCpuTrace final {
public:
	static constexpr unsigned int kCapacity = 4096;

	bool IsEnabled() const noexcept { return m_Enabled; }

	void Append(const char* stage, unsigned long long frame, long long begin_tick, long long end_tick, long long hr, long long result_value) noexcept {
		try {
			if (!m_Enabled) { return; }
			if (m_RowCount >= kCapacity) { ++m_Dropped; return; }
			if (begin_tick <= 0 || end_tick < begin_tick) { RecordError(); return; }
			double ms = 0.0;
			if (m_Frequency.QuadPart > 0) {
				ms = static_cast<double>(end_tick - begin_tick) / static_cast<double>(m_Frequency.QuadPart) * 1000.0;
			}
			if (!(ms >= 0.0) || !std::isfinite(ms)) { ms = 0.0; }
			Row& row = m_Rows[m_RowCount];
			row.Frame = frame;
			row.Stage = (stage != nullptr) ? stage : "";
			row.BeginTick = begin_tick;
			row.EndTick = end_tick;
			row.DurationMs = ms;
			row.Hr = hr;
			row.ResultValue = result_value;
			++m_RowCount;
		}
		catch (...) {
			WarnOnce();
		}
	}

	// 1区間の計測. 無効時は時計を読まない.
	class Scope final {
	public:
		Scope(ComputeCpuTrace& trace, const char* stage, unsigned long long frame) noexcept
			: m_Trace{ trace }
			, m_Stage{ stage }
			, m_Frame{ frame }
			, m_Begin{ 0 }
			, m_Hr{ -1 }
			, m_Result{ -1 }
			, m_Active{ trace.IsEnabled() } {
			if (m_Active) {
				LARGE_INTEGER now = {};
				if (!::QueryPerformanceCounter(&now)) { m_Active = false; m_Trace.RecordError(); return; }
				m_Begin = now.QuadPart;
			}
		}

		~Scope() noexcept {
			if (!m_Active) { return; }
			LARGE_INTEGER now = {};
			if (!::QueryPerformanceCounter(&now)) { m_Trace.RecordError(); return; }
			m_Trace.Append(m_Stage, m_Frame, m_Begin, now.QuadPart, m_Hr, m_Result);
		}

		Scope(const Scope&) = delete;
		Scope& operator=(const Scope&) = delete;
		Scope(Scope&&) = delete;
		Scope& operator=(Scope&&) = delete;

		// HRESULTを持たない区間は-1のままにする.
		void SetHr(long long hr) noexcept { m_Hr = hr; }
		// boolやフェンス値などHRESULTでない値はこちらへ入れる.
		void SetResult(long long result_value) noexcept { m_Result = result_value; }

	private:
		ComputeCpuTrace&  m_Trace;
		const char*       m_Stage;
		unsigned long long m_Frame;
		long long         m_Begin;
		long long         m_Hr;
		long long         m_Result;
		bool              m_Active;
	};

	explicit ComputeCpuTrace(const char* suffix) noexcept
		: m_File{ INVALID_HANDLE_VALUE }
		, m_Frequency{}
		, m_RowCount{ 0 }
		, m_Dropped{ 0 }
		, m_Error{ 0 }
		, m_Enabled{ false }
		, m_Warned{ false } {
		try {
			char base_path[1024] = {};
			const DWORD length = ::GetEnvironmentVariableA("SENZAN_COMPUTE_CPU_TRACE", base_path, sizeof(base_path));
			if (length == 0) { return; }
			if (length >= sizeof(base_path)) { WarnOnce(); return; }
			if (!::QueryPerformanceFrequency(&m_Frequency) || m_Frequency.QuadPart <= 0) { WarnOnce(); return; }

			char path[1200] = {};
			if (!BuildPath(base_path, length, suffix, path, sizeof(path))) { WarnOnce(); return; }

			// 既存ファイルは上書きしない(試行ごとに別ファイルとして残す).
			HANDLE file = ::CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (file == INVALID_HANDLE_VALUE) { WarnOnce(); return; }

			const char header[] = "frame,stage,begin_tick,end_tick,duration_ms,hr,result_value,frequency\n";
			DWORD written = 0;
			if (!::WriteFile(file, header, sizeof(header) - 1, &written, nullptr) || written != sizeof(header) - 1) {
				::CloseHandle(file);
				WarnOnce();
				return;
			}
			m_File = file;
			m_Enabled = true;
		}
		catch (...) {
			WarnOnce();
		}
	}

	~ComputeCpuTrace() noexcept {
		if (m_File == INVALID_HANDLE_VALUE) { return; }
		try {
			// 毎フレームは書かず、自然終了時にまとめて吐く(強制終了時はここが走らず取りこぼす).
			for (unsigned int i = 0; i < m_RowCount; ++i) {
				const Row& row = m_Rows[i];
				char line[256] = {};
				const int length = sprintf_s(line, sizeof(line), "%llu,%s,%lld,%lld,%.3f,%lld,%lld,%lld\n",
					row.Frame, row.Stage, row.BeginTick, row.EndTick, row.DurationMs, row.Hr, row.ResultValue, m_Frequency.QuadPart);
				if (length <= 0) { RecordError(); continue; }
				DWORD written = 0;
				if (!::WriteFile(m_File, line, static_cast<DWORD>(length), &written, nullptr) || written != static_cast<DWORD>(length)) {
					RecordError();
				}
			}

			char trailer[128] = {};
			const int length = sprintf_s(trailer, sizeof(trailer), "#rows=%u,capacity=%u,dropped=%u,error=%u\n",
				m_RowCount, kCapacity, m_Dropped, m_Error);
			if (length > 0) {
				DWORD written = 0;
				if (!::WriteFile(m_File, trailer, static_cast<DWORD>(length), &written, nullptr) || written != static_cast<DWORD>(length)) {
					RecordError();
				}
			}
			else { RecordError(); }
		}
		catch (...) { RecordError(); }
		if (!::CloseHandle(m_File)) { RecordError(); }
		m_File = INVALID_HANDLE_VALUE;
	}

	ComputeCpuTrace(const ComputeCpuTrace&) = delete;
	ComputeCpuTrace& operator=(const ComputeCpuTrace&) = delete;
	ComputeCpuTrace(ComputeCpuTrace&&) = delete;
	ComputeCpuTrace& operator=(ComputeCpuTrace&&) = delete;
	void RecordError() noexcept { ++m_Error; WarnOnce(); }

private:
	struct Row {
		unsigned long long Frame;
		const char*        Stage;
		long long          BeginTick;
		long long          EndTick;
		double             DurationMs;
		long long          Hr;
		long long          ResultValue;
	};

	static bool BuildPath(const char* base, size_t base_length, const char* suffix, char* out, size_t out_size) noexcept {
		const size_t suffix_length = std::strlen(suffix);
		if (base_length + suffix_length + 1 > out_size) { return false; }
		std::memcpy(out, base, base_length);
		std::memcpy(out + base_length, suffix, suffix_length);
		out[base_length + suffix_length] = '\0';
		return true;
	}

	void WarnOnce() noexcept {
		if (!m_Warned) {
			m_Warned = true;
			::OutputDebugStringA("Compute CPU trace unavailable.\n");
		}
	}

	HANDLE            m_File;
	LARGE_INTEGER     m_Frequency;
	unsigned int      m_RowCount;
	unsigned int      m_Dropped;
	unsigned int      m_Error;
	bool              m_Enabled;
	bool              m_Warned;
	Row               m_Rows[kCapacity];
};

ComputeCpuTrace& GetComputeCpuTrace() {
	static ComputeCpuTrace s_Trace(".device.csv");
	return s_Trace;
}

} // namespace
#endif

namespace {

// 既定はSyncInterval=1のまま、比較実行のときだけ0へ切り替える(プロセス内で1度だけ読む).
UINT GetPresentSyncIntervalForCompare() noexcept
{
	static const UINT s_Interval = []() noexcept -> UINT {
		char value[2] = {};
		const DWORD length = ::GetEnvironmentVariableA("SENZAN_PRESENT_SYNC_COMPARE", value, sizeof(value));
		if (length == 0) { return 1; }
		if (length >= sizeof(value)) {
			::OutputDebugStringA("Present sync compare value is too long; using SyncInterval=1.\n");
			return 1;
		}
		if (value[0] == '1') { return 1; }
		if (value[0] == '0') { return 0; }
		::OutputDebugStringA("Present sync compare value is invalid; using SyncInterval=1.\n");
		return 1;
	}();
	return s_Interval;
}

// 入力取得後の描画再開を早めるため、既定で待機可能スワップチェーンを使う(プロセス内で1度だけ読む).
bool IsPresentWaitableCompareEnabled() noexcept
{
	static const bool s_Enabled = []() noexcept -> bool {
		char value[2] = {};
		const DWORD length = ::GetEnvironmentVariableA("SENZAN_PRESENT_WAITABLE_COMPARE", value, sizeof(value));
		if (length == 0) { return true; }
		if (length >= sizeof(value)) {
			::OutputDebugStringA("Present waitable compare value is too long; using disabled.\n");
			return false;
		}
		if (value[0] == '0') { return false; }
		if (value[0] == '1') { return true; }
		::OutputDebugStringA("Present waitable compare value is invalid; using disabled.\n");
		return false;
	}();
	return s_Enabled;
}

} // namespace

// このスレッドが並列記録中に使う専用コマンドリスト(nullptrならメインリスト側).
// ワーカースレッドは1フレームでjoinされるため、この領域がフレームを跨いで残ることは無い.
static thread_local ID3D12GraphicsCommandList* tls_pRecordingParallelCmdList = nullptr;


// 初期化.
DirectX12::DirectX12()
	: m_upFrameRewind                   { }
	, m_hWnd                            { nullptr }
	, m_pDxgiFactory                    { nullptr }
	, m_pSwapChain                      { nullptr }
	, m_SwapChainDesc                   { }
	, m_pDevice12                       { nullptr }
	, m_pCmdAllocators                  { }
	, m_pCmdLists                       { }
	, m_ActiveMainListIndex             { 0 }
	, m_bMainListClosed                 { }
	, m_pParallelCmdAllocators          { }
	, m_pParallelCmdLists               { }
	, m_bParallelSlotClosed             { }
	, m_pCmdQueue                       { nullptr }
	, m_cpComputeQueue                  { nullptr }
	, m_pComputeFence                   { nullptr }
	, m_ComputeFenceValue               { 0 }
	, m_upAsyncComputeDemo              { }
	, m_FrameIndex                      { 0 }
	, m_bUseOffscreenScene              { false }
	, m_pRenderTargetViewHeap           { nullptr }
	, m_pBackBuffer                     { }
	, m_pDepthBuffer                    { nullptr }
	, m_pDepthHeap                      { nullptr }
	, m_pDepthSRVHeap                   { nullptr }
	, m_DepthClearValue                 { }
	, m_pSceneColorBuffer               { nullptr }
	, m_pSceneColorRTVHeap              { nullptr }
	, m_pImGuiManagerForSceneSrv        { nullptr }
	, m_SceneColorWidth                 { 0 }
	, m_SceneColorHeight                { 0 }
	, m_SceneColorResizeRequested       { false }
	, m_SceneColorRequestedWidth        { 0 }
	, m_SceneColorRequestedHeight       { 0 }
	, m_pEditorSceneColorBuffer         { nullptr }
	, m_pEditorSceneColorRTVHeap        { nullptr }
	, m_pEditorDepthBuffer              { nullptr }
	, m_pEditorDepthHeap                { nullptr }
	, m_pImGuiManagerForEditorSrv       { nullptr }
	, m_EditorSceneColorWidth           { 0 }
	, m_EditorSceneColorHeight          { 0 }
	, m_EditorSceneColorResizeRequested { false }
	, m_EditorSceneColorRequestedWidth  { 0 }
	, m_EditorSceneColorRequestedHeight { 0 }
	, m_pSceneConstBuff                 { }
	, m_pMappedSceneData                { }
	, m_pEditorSceneConstBuff           { }
	, m_pEditorMappedSceneData          { }
	, m_bDrawingEditorPass              { false }
	, m_ViewMatrix                      { DirectX::XMMatrixIdentity() }
	, m_ProjMatrix                      { DirectX::XMMatrixIdentity() }
	, m_EyePosition                     { 0.0f, 0.0f, 0.0f }
	, m_LightViewMatrix                 { DirectX::XMMatrixIdentity() }
	, m_LightProjMatrix                 { DirectX::XMMatrixIdentity() }
	, m_LightDirection                  { 0.0f, -1.0f, 0.0f, 0.003f }
	, m_LightColor                      { 1.0f, 1.0f, 1.0f, 0.0f } // a=0: SetLight()未呼び出しの間は影サンプリングを無効化.
	, m_pFence                          { nullptr }
	, m_FenceValue                      { 0 }
	, m_hFenceEvent                     { nullptr }
	, m_hFrameLatencyWaitable           { nullptr }
	, m_FrameFenceValues                { }
	, m_pPipelineState                  { nullptr }
	, m_pRootSignature                  { nullptr }
	, m_pViewport                       { }
	, m_pScissorRect                    { }
	, m_pSceneColorViewport             { }
	, m_pSceneColorScissorRect          { }
	, m_pEditorSceneColorViewport       { }
	, m_pEditorSceneColorScissorRect    { }
	, m_LoadLambdaTable                 { }
	, m_ResourceTable                   { }
	, m_TexturePathAliases              { }
	, m_TextureCacheStats               { }
	, m_pGpuQueryHeap                   { nullptr }
	, m_pGpuQueryReadback               { nullptr }
	, m_pMappedGpuQueries               { nullptr }
	, m_GpuTimestampFrequency           { 0 }
	, m_GpuTimestampMask                { 0 }
	, m_GpuDuplicateTimestampMask       { 0 }
	, m_ResolvedGpuTimestampMasks       { }
	, m_ResolvedGpuDuplicateMasks       { }
{
}

DirectX12::~DirectX12()
{
	// 計算デモの資源は最後の送信が完了してから解放する.
	if (m_upAsyncComputeDemo && m_ComputeFenceValue != 0) {
		WaitFenceOrTerminateOnDeviceLoss(m_pComputeFence.Get(), m_hFenceEvent, m_ComputeFenceValue);
	}
	m_upAsyncComputeDemo.reset();

	if (m_hFenceEvent != nullptr)
	{
		CloseHandle(m_hFenceEvent);
		m_hFenceEvent = nullptr;
	}
	if (m_hFrameLatencyWaitable != nullptr)
	{
		CloseHandle(m_hFrameLatencyWaitable);
		m_hFrameLatencyWaitable = nullptr;
	}
}

bool DirectX12::Create(HWND hWnd)
{
	m_hWnd = hWnd;

#if _DEBUG
	// デバッグレイヤーをオン.
	EnableDebuglayer();

#endif // _DEBUG

	try {
		
		// DXGIの生成.
		CreateDXGIFactory(
			m_pDxgiFactory);
	
		// コマンド類の生成.
		CreateCommandObject(
			m_pCmdQueue);
		
		// スワップチェーンの生成.
		CreateSwapChain(
			m_pSwapChain);

		// レンダーターゲットの作成.
		CreateRenderTarget(
			m_pRenderTargetViewHeap,
			m_pBackBuffer);

		// テクスチャロードテーブルの作成.
		CreateTextureLoadTable();

		// 深度バッファの作成.
		CreateDepthDesc(
			m_pDepthBuffer, 
			m_pDepthHeap,
			m_pDepthSRVHeap);
		
		// ビューの設定.
		CreateSceneDesc();

		// フェンスの表示.
		CreateFance(
			m_pFence);

		// GPUタイムスタンプクエリ(簡易プロファイラ用).
		CreateGpuQueryResources();

		// 巻き戻り演出用リングバッファ.
		m_upFrameRewind = std::make_unique<FrameRewind>(*this);
		m_upFrameRewind->Create();
	}
	catch(const std::runtime_error& Msg) {

		// エラーメッセージを表示.
		std::wstring WStr = MyString::StringToWString(Msg.what());
		_ASSERT_EXPR(false, WStr.c_str());
		return false;
	}
	
	return true;
}
// カメラ行列を設定する(実際の入力処理はCameraBase派生クラス側が担当する).
void DirectX12::SetCamera(const DirectX::XMMATRIX& View, const DirectX::XMMATRIX& Proj, const DirectX::XMFLOAT3& Eye)
{
	m_ViewMatrix = View;
	m_ProjMatrix = Proj;
	m_EyePosition = Eye;
}

// 平行光源を設定する(実際のライト状態はDirectionLightクラス側が担当する).
void DirectX12::SetLight(
	const DirectX::XMMATRIX& LightView,
	const DirectX::XMMATRIX& LightProj,
	const DirectX::XMFLOAT4& Direction,
	const DirectX::XMFLOAT4& Color)
{
	m_LightViewMatrix = LightView;
	m_LightProjMatrix = LightProj;
	m_LightDirection  = Direction;
	m_LightColor      = Color;
}

// 更新
void DirectX12::Update()
{
#if _DEBUG
	ComputeCpuTrace& trace = GetComputeCpuTrace();
	static unsigned long long s_trace_frame = 0;
	++s_trace_frame;
	ComputeCpuTrace::Scope update_scope(trace, "update.total", s_trace_frame);
#endif

	{
#if _DEBUG
		ComputeCpuTrace::Scope scene_scope(trace, "scene_buffer", s_trace_frame);
#endif
		UpdateSceneBuffer(); // 更新
	}

	// デバイスごとに計算デモを初期化し、成功後に実行する.
	if (!m_upAsyncComputeDemo)
	{
#if _DEBUG
		ComputeCpuTrace::Scope init_scope(trace, "compute.initialize", s_trace_frame);
#endif
		auto up_demo = std::make_unique<AsyncComputeDemo>();
		const bool demo_ok = up_demo->Initialize(m_pDevice12.Get(), *this);
#if _DEBUG
		init_scope.SetResult(demo_ok ? 1 : 0);
#endif
		if (!demo_ok) { return; }
		m_upAsyncComputeDemo = std::move(up_demo);
	}

#if _DEBUG
	ComputeCpuTrace::Scope tick_scope(trace, "compute.tick", s_trace_frame);
#endif
	m_upAsyncComputeDemo->Tick(*this);
}

void DirectX12::UpdateSceneBuffer()
{
	// この時点ではまだ今フレームのBeginDraw()が呼ばれておらずm_FrameIndexは前フレームの値のままなので、
	// ここではm_FrameIndexを使わずGetCurrentBackBufferIndex()を直接問い合わせて今フレーム用のスロットを
	// 求める(Present()を挟まない限りBeginDraw()が求める値と一致する. m_FrameIndex経由だと1フレーム分
	// 古いスロットへ書き込んでしまい、GPUがまだ読んでいる前フレーム分のバッファを壊す競合になる).
	if (!m_pSwapChain) { return; }

	const UINT frame_index = m_pSwapChain->GetCurrentBackBufferIndex();
	SceneData* p_scene_data = m_pMappedSceneData[frame_index];

	if (p_scene_data)
	{
		// カメラ行列はSetCamera()で設定済みのものをそのまま使う.
		p_scene_data->view = m_ViewMatrix;
		p_scene_data->proj = m_ProjMatrix;
		p_scene_data->eye  = m_EyePosition;

		// 平行光源はSetLight()で設定済みのものをそのまま使う(SetLight()未呼び出し時は影無しで動かす).
		p_scene_data->lightView      = m_LightViewMatrix;
		p_scene_data->lightProj      = m_LightProjMatrix;
		p_scene_data->lightDirection = m_LightDirection;
		p_scene_data->lightColor     = m_LightColor;
	}
	else
	{
		std::cerr << "Warning: m_pMappedSceneData[" << frame_index << "] is null in UpdateSceneBuffer()." << std::endl;
	}
}

void DirectX12::UpdateEditorSceneBuffer(const DirectX::XMMATRIX& View, const DirectX::XMMATRIX& Proj, const DirectX::XMFLOAT3& Eye)
{
	// UpdateSceneBuffer()と同じく今フレーム用のスロットを直接求める(m_FrameIndexは前フレームの値のままのため).
	if (!m_pSwapChain) { return; }

	const UINT frame_index = m_pSwapChain->GetCurrentBackBufferIndex();
	SceneData* p_scene_data = m_pEditorMappedSceneData[frame_index];

	if (p_scene_data)
	{
		p_scene_data->view = View;
		p_scene_data->proj = Proj;
		p_scene_data->eye  = Eye;

		// 太陽光は視点に依存しないため1系統目と同値を写す(別管理はしない).
		p_scene_data->lightView      = m_LightViewMatrix;
		p_scene_data->lightProj      = m_LightProjMatrix;
		p_scene_data->lightDirection = m_LightDirection;
		p_scene_data->lightColor     = m_LightColor;
	}
	else
	{
		std::cerr << "Warning: m_pEditorMappedSceneData[" << frame_index << "] is null in UpdateEditorSceneBuffer()." << std::endl;
	}
}

// 比較用スワップチェーンの準備完了待ち. タイムアウトは描画失敗ではなく「まだ描かない」の合図.
bool DirectX12::WaitForPresentReady()
{
	if (m_hFrameLatencyWaitable == nullptr) { return true; }

	const HANDLE waitable = m_hFrameLatencyWaitable;
	// メッセージ/デバイス異常を拾う上限で、固定の遅延待ちではない.
	constexpr DWORD kPollTimeoutMs = 100;

#if _DEBUG
	PresentWaitTrace& trace = GetPresentWaitTrace();
	const bool trace_on = trace.IsEnabled();
	std::chrono::steady_clock::time_point begin{};
	std::chrono::steady_clock::time_point end{};
	LARGE_INTEGER qpc_begin = {};
	LARGE_INTEGER qpc_end = {};
	unsigned long long completed_before = 0;
	if (trace_on) {
		begin = std::chrono::steady_clock::now();
		if (m_pFence.Get() != nullptr) { completed_before = m_pFence->GetCompletedValue(); }
		if (!::QueryPerformanceCounter(&qpc_begin)) { qpc_begin.QuadPart = 0; }
	}
#endif

	const DWORD wait_result = ::MsgWaitForMultipleObjectsEx(1, &waitable, kPollTimeoutMs, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
	const DWORD wait_error = (wait_result == WAIT_FAILED) ? ::GetLastError() : 0;

#if _DEBUG
	if (trace_on) {
		end = std::chrono::steady_clock::now();
		if (!::QueryPerformanceCounter(&qpc_end)) { qpc_end.QuadPart = 0; }
	}
	const auto append_trace = [&](const char* event) {
		if (!trace_on) { return; }
		unsigned long long completed_after = 0;
		if (m_pFence.Get() != nullptr) { completed_after = m_pFence->GetCompletedValue(); }
		const double ms = std::chrono::duration<double, std::milli>(end - begin).count();
		// 次フレームのフェンス値ではなく、最後に投入済みの値を残す.
		trace.Append(event, static_cast<unsigned long long>(GetCurrentBackBufferIndex()), ms,
			static_cast<unsigned long long>(m_FenceValue), completed_before, completed_after, -1, -1,
			qpc_begin.QuadPart, qpc_end.QuadPart);
	};
#endif

	if (wait_result == WAIT_OBJECT_0)
	{
#if _DEBUG
		append_trace("present_ready");
#endif
		return true;
	}

	if (wait_result == WAIT_OBJECT_0 + 1)
	{
#if _DEBUG
		append_trace("present_ready_message");
#endif
		return false;
	}

	if (wait_result == WAIT_TIMEOUT)
	{
#if _DEBUG
		append_trace("present_ready_timeout");
#endif
		const HRESULT device_removed_reason = m_pDevice12->GetDeviceRemovedReason();
		if (device_removed_reason != S_OK)
		{
			char message[256] = {};
			sprintf_s(message, "WaitForPresentReady: GPU device removed. DeviceRemovedReason=0x%08lX\n",
				static_cast<unsigned long>(device_removed_reason));
			throw std::runtime_error(message);
		}
		return false;
	}

#if _DEBUG
	append_trace("present_ready_failed");
#endif
	char message[256] = {};
	sprintf_s(message, "WaitForPresentReady: unexpected wait result. Result=0x%08lX LastError=0x%08lX\n",
		static_cast<unsigned long>(wait_result), static_cast<unsigned long>(wait_error));
	throw std::runtime_error(message);
}

void DirectX12::WaitForFrameResources()
{
	const UINT frame_index = GetCurrentBackBufferIndex();
	const UINT64 target = m_FrameFenceValues[frame_index];
#if _DEBUG
	const bool trace_on = GetPresentWaitTrace().IsEnabled();
	std::chrono::steady_clock::time_point begin{};
	UINT64 completed_before = 0;
	if (trace_on) {
		begin = std::chrono::steady_clock::now();
		if (m_pFence.Get() != nullptr) { completed_before = m_pFence->GetCompletedValue(); }
	}
#endif

	WaitFenceOrTerminateOnDeviceLoss(m_pFence.Get(), m_hFenceEvent, target);

#if _DEBUG
	if (trace_on) {
		const UINT64 completed_after = m_pFence->GetCompletedValue();
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
		GetPresentWaitTrace().Append("frame_resources", frame_index, ms, target, completed_before, completed_after, -1, -1);
	}
#endif
}

#if _DEBUG
void DirectX12::TraceInputPollEnd()
{
	PresentWaitTrace& trace = GetPresentWaitTrace();
	// 無効時はスロットやフェンスにも触らない.
	if (!trace.IsEnabled()) { return; }

	LARGE_INTEGER tick = {};
	// 取れなかった場合は0のまま出し、有効な時刻として扱わせない.
	if (!::QueryPerformanceCounter(&tick)) { tick.QuadPart = 0; }

	trace.Append("input_poll_end", static_cast<unsigned long long>(GetCurrentBackBufferIndex()), 0.0,
		static_cast<unsigned long long>(m_FenceValue), 0, 0, -1, -1, tick.QuadPart, tick.QuadPart);
}
#endif

void DirectX12::BeginDraw(bool UseOffscreenScene)
{
	if (m_SceneColorResizeRequested)
	{
		WaitForGPU();
		ResizeSceneColorTarget(m_SceneColorRequestedWidth, m_SceneColorRequestedHeight);
		m_SceneColorResizeRequested = false;
	}

	// このフレームで使うバックバッファのインデックス(EndDraw()まで使い回す).
	m_FrameIndex = m_pSwapChain->GetCurrentBackBufferIndex();
	m_bUseOffscreenScene = UseOffscreenScene;
	m_GpuTimestampMask = 0;
	m_GpuDuplicateTimestampMask = 0;

	// このバックバッファ用のアロケータをGPUがまだ使用中でないか確認してからReset()する.
	// (Reset()は「そのアロケータから確保したコマンドの実行がGPU側で全て終わっている」場合のみ有効.
	// 通常は2フレーム前(FrameBufferCount=2)の処理なので、ここではほぼ待たない.
	// これによりPresentの直後に毎回GPUの完了を待つ必要がなくなり、CPUとGPUが並行して動ける).
	// メイン3本+並列スロット全てが同一フレームの同一フェンス値で実行されるため、
	// 1つのフェンス値で全部のアロケータの再利用可否を管理できる).
	WaitForFrameResources();

	// メインリスト(前半/後半/終端)と並列記録スロットをフレーム先頭でまとめて初期化する.
	for (UINT i = 0; i < MainListCount; ++i) {
		m_pCmdAllocators[m_FrameIndex][i]->Reset();
		m_pCmdLists[i]->Reset(m_pCmdAllocators[m_FrameIndex][i].Get(), nullptr);
		m_bMainListClosed[i] = false;
	}
	for (UINT Slot = 0; Slot < ParallelRecordSlotCount; ++Slot) {
		m_pParallelCmdAllocators[m_FrameIndex][Slot]->Reset();
		m_pParallelCmdLists[Slot]->Reset(m_pParallelCmdAllocators[m_FrameIndex][Slot].Get(), nullptr);
		m_bParallelSlotClosed[Slot] = false;
	}
	tls_pRecordingParallelCmdList = nullptr;
	m_ActiveMainListIndex = 0;

	ID3D12GraphicsCommandList* p_cmd_list = CurrentMainCmdList();

	if (UseOffscreenScene)
	{
		// 3DシーンはオフスクリーンのシーンカラーバッファへPIXEL_SHADER_RESOURCE→RENDER_TARGETで描く
		// (実際のバックバッファはPrepareUIRenderTarget()でImGui用に別途RENDER_TARGETへ遷移させる.
		// Scene ViewパネルがこのバッファをImGui::Image()でサンプルする).
		auto Barrier = CD3DX12_RESOURCE_BARRIER::Transition(m_pSceneColorBuffer.Get(),
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
		p_cmd_list->ResourceBarrier(1, &Barrier);

		// レンダーターゲットを指定(オフスクリーンのシーンカラーバッファ).
		auto rtvH = m_pSceneColorRTVHeap->GetCPUDescriptorHandleForHeapStart();

		// 深度を指定.
		auto DSVHeapPointer = m_pDepthHeap->GetCPUDescriptorHandleForHeapStart();
		p_cmd_list->OMSetRenderTargets(1, &rtvH, false, &DSVHeapPointer);
		p_cmd_list->ClearDepthStencilView(DSVHeapPointer, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

		// 画面クリア.
		float ClearColor[] = { 0.f,0.f,0.f,1.0f };
		p_cmd_list->ClearRenderTargetView(rtvH, ClearColor, 0, nullptr);

		//ビューポート、0.シザー矩形のセット.
		p_cmd_list->RSSetViewports(1, m_pSceneColorViewport.get());
		p_cmd_list->RSSetScissorRects(1, m_pSceneColorScissorRect.get());
	}
	else
	{
		// 実際のバックバッファへ直接描画する(MainScene用).
		auto Barrier = CD3DX12_RESOURCE_BARRIER::Transition(m_pBackBuffer[m_FrameIndex].Get(),
			D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
		p_cmd_list->ResourceBarrier(1, &Barrier);

		auto rtvH = m_pRenderTargetViewHeap->GetCPUDescriptorHandleForHeapStart();
		rtvH.ptr += m_FrameIndex * m_pDevice12->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

		auto DSVHeapPointer = m_pDepthHeap->GetCPUDescriptorHandleForHeapStart();
		p_cmd_list->OMSetRenderTargets(1, &rtvH, false, &DSVHeapPointer);
		p_cmd_list->ClearDepthStencilView(DSVHeapPointer, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

		float ClearColor[] = { 0.f,0.f,0.f,1.0f };
		p_cmd_list->ClearRenderTargetView(rtvH, ClearColor, 0, nullptr);

		p_cmd_list->RSSetViewports(1, m_pViewport.get());
		p_cmd_list->RSSetScissorRects(1, m_pScissorRect.get());
	}
}

void DirectX12::RestoreMainRenderTargets()
{
	ID3D12GraphicsCommandList* p_cmd_list = CurrentMainCmdList();

	// エディターScene Viewの2パス目記録中は2系統目のターゲットへ復帰させる
	// (シャドウ深度パス等の後に1系統目へ戻してしまうと2パス目の絵が1パス目と同じ行列で描かれる).
	if (m_bDrawingEditorPass && m_pEditorSceneColorBuffer)
	{
		auto rtvH = m_pEditorSceneColorRTVHeap->GetCPUDescriptorHandleForHeapStart();
		auto DSVHeapPointer = m_pEditorDepthHeap->GetCPUDescriptorHandleForHeapStart();
		p_cmd_list->OMSetRenderTargets(1, &rtvH, false, &DSVHeapPointer);
		p_cmd_list->RSSetViewports(1, m_pEditorSceneColorViewport.get());
		p_cmd_list->RSSetScissorRects(1, m_pEditorSceneColorScissorRect.get());
		return;
	}

	if (m_bUseOffscreenScene)
	{
		// オフスクリーンのシーンカラーバッファへ復帰.
		auto rtvH = m_pSceneColorRTVHeap->GetCPUDescriptorHandleForHeapStart();
		auto DSVHeapPointer = m_pDepthHeap->GetCPUDescriptorHandleForHeapStart();
		p_cmd_list->OMSetRenderTargets(1, &rtvH, false, &DSVHeapPointer);
		p_cmd_list->RSSetViewports(1, m_pSceneColorViewport.get());
		p_cmd_list->RSSetScissorRects(1, m_pSceneColorScissorRect.get());
	}
	else
	{
		// バックバッファへ復帰.
		auto rtvH = m_pRenderTargetViewHeap->GetCPUDescriptorHandleForHeapStart();
		rtvH.ptr += m_FrameIndex * m_pDevice12->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

		auto DSVHeapPointer = m_pDepthHeap->GetCPUDescriptorHandleForHeapStart();
		p_cmd_list->OMSetRenderTargets(1, &rtvH, false, &DSVHeapPointer);
		p_cmd_list->RSSetViewports(1, m_pViewport.get());
		p_cmd_list->RSSetScissorRects(1, m_pScissorRect.get());
	}
}

// ===== 敗北時巻き戻り演出(FrameRewindへの委譲) =====

// 毎フレーム、現在のバックバッファ内容を縮小リングへ1枚保存する.
void DirectX12::CaptureForRewind()
{
	if (m_upFrameRewind) { m_upFrameRewind->Capture(); }
}

void DirectX12::ResetRewindHistory() noexcept
{
	if (m_upFrameRewind) { m_upFrameRewind->ResetHistory(); }
}

void DirectX12::SetRewindCaptureEnabled(bool Enabled) noexcept
{
	if (m_upFrameRewind) { m_upFrameRewind->SetCaptureEnabled(Enabled); }
}

// 巻き戻り逆再生を開始する.
bool DirectX12::StartRewindPlayback()
{
	return m_upFrameRewind ? m_upFrameRewind->StartPlayback() : false;
}

// 巻き戻り逆再生を1フレーム分描画する.
void DirectX12::DrawRewindFrame()
{
	if (m_upFrameRewind) { m_upFrameRewind->DrawPlaybackFrame(); }
}

// 巻き戻り逆再生中か.
bool DirectX12::IsRewindActive() const noexcept
{
	return m_upFrameRewind && m_upFrameRewind->IsActive();
}

void DirectX12::PrepareUIRenderTarget()
{
	ID3D12GraphicsCommandList* p_cmd_list = CurrentMainCmdList();

	// オフスクリーンのシーンカラーバッファをRENDER_TARGET→PIXEL_SHADER_RESOURCEへ
	// (このフレームのImGui::Image()でサンプルできるようにする).
	auto ToSrv = CD3DX12_RESOURCE_BARRIER::Transition(m_pSceneColorBuffer.Get(),
		D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
	p_cmd_list->ResourceBarrier(1, &ToSrv);

	// 実際のバックバッファをImGui描画用にPRESENT→RENDER_TARGETへ(EndDraw()で戻す).
	auto ToRt = CD3DX12_RESOURCE_BARRIER::Transition(m_pBackBuffer[m_FrameIndex].Get(),
		D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
	p_cmd_list->ResourceBarrier(1, &ToRt);

	auto rtvH = m_pRenderTargetViewHeap->GetCPUDescriptorHandleForHeapStart();
	rtvH.ptr += m_FrameIndex * m_pDevice12->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

	p_cmd_list->OMSetRenderTargets(1, &rtvH, false, nullptr);

	// ドッキングされていない隙間に前フレームの残像が出ないようクリアする(ImGuiパネルは後で上書きされる).
	float ClearColor[] = { 0.f,0.f,0.f,1.0f };
	p_cmd_list->ClearRenderTargetView(rtvH, ClearColor, 0, nullptr);

	p_cmd_list->RSSetViewports(1, m_pViewport.get());
	p_cmd_list->RSSetScissorRects(1, m_pScissorRect.get());
}

void DirectX12::BeginEditorScenePass()
{
	if (m_EditorSceneColorResizeRequested)
	{
		WaitForGPU();
		ResizeEditorSceneColorTarget(m_EditorSceneColorRequestedWidth, m_EditorSceneColorRequestedHeight);
		m_EditorSceneColorResizeRequested = false;
	}

	if (!m_pEditorSceneColorBuffer) { return; }

	ID3D12GraphicsCommandList* p_cmd_list = CurrentMainCmdList();

	// 1系統目のバッファには触らない(PostProcess::Apply()が1系統目の遷移を所有しているため.
	// ここでSRVへ遷移させると後段のバリアと状態が食い違う).
	auto Barrier = CD3DX12_RESOURCE_BARRIER::Transition(m_pEditorSceneColorBuffer.Get(),
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
	p_cmd_list->ResourceBarrier(1, &Barrier);

	auto rtvH = m_pEditorSceneColorRTVHeap->GetCPUDescriptorHandleForHeapStart();

	auto DSVHeapPointer = m_pEditorDepthHeap->GetCPUDescriptorHandleForHeapStart();
	p_cmd_list->OMSetRenderTargets(1, &rtvH, false, &DSVHeapPointer);
	p_cmd_list->ClearDepthStencilView(DSVHeapPointer, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

	float ClearColor[] = { 0.f,0.f,0.f,1.0f };
	p_cmd_list->ClearRenderTargetView(rtvH, ClearColor, 0, nullptr);

	p_cmd_list->RSSetViewports(1, m_pEditorSceneColorViewport.get());
	p_cmd_list->RSSetScissorRects(1, m_pEditorSceneColorScissorRect.get());

	// 以降の描画が2系統目の定数バッファを参照するよう切り替える.
	m_bDrawingEditorPass = true;
}

void DirectX12::EndEditorScenePass()
{
	if (!m_pEditorSceneColorBuffer) { return; }

	ID3D12GraphicsCommandList* p_cmd_list = CurrentMainCmdList();

	auto ToSrv = CD3DX12_RESOURCE_BARRIER::Transition(m_pEditorSceneColorBuffer.Get(),
		D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
	p_cmd_list->ResourceBarrier(1, &ToSrv);

	m_bDrawingEditorPass = false;
}

void DirectX12::CreateSceneColorTarget(ImGuiManager& ImGuiMgr)
{
	m_pImGuiManagerForSceneSrv = &ImGuiMgr;

	DXGI_SWAP_CHAIN_DESC1 Desc = {};
	MyAssert::IsFailed(
		_T("スワップチェーンの取り出し(シーンカラーバッファ用)"),
		&IDXGISwapChain4::GetDesc1, m_pSwapChain.Get(),
		&Desc);

	ResizeSceneColorTarget(Desc.Width, Desc.Height);
}

void DirectX12::CreateEditorSceneColorTarget(ImGuiManager& ImGuiMgr)
{
	m_pImGuiManagerForEditorSrv = &ImGuiMgr;

	DXGI_SWAP_CHAIN_DESC1 Desc = {};
	MyAssert::IsFailed(
		_T("スワップチェーンの取り出し(エディターシーンカラーバッファ用)"),
		&IDXGISwapChain4::GetDesc1, m_pSwapChain.Get(),
		&Desc);

	ResizeEditorSceneColorTarget(Desc.Width, Desc.Height);
}

void DirectX12::RequestSceneColorResize(UINT Width, UINT Height) noexcept
{
	if (Width == 0 || Height == 0)
	{
		return;
	}

	if (Width == m_SceneColorWidth && Height == m_SceneColorHeight)
	{
		return;
	}

	m_SceneColorRequestedWidth = Width;
	m_SceneColorRequestedHeight = Height;
	m_SceneColorResizeRequested = true;
}

void DirectX12::RequestEditorSceneColorResize(UINT Width, UINT Height) noexcept
{
	if (Width == 0 || Height == 0)
	{
		return;
	}

	if (Width == m_EditorSceneColorWidth && Height == m_EditorSceneColorHeight)
	{
		return;
	}

	m_EditorSceneColorRequestedWidth = Width;
	m_EditorSceneColorRequestedHeight = Height;
	m_EditorSceneColorResizeRequested = true;
}

void DirectX12::OnWindowResize(UINT Width, UINT Height)
{
	if (Width == 0 || Height == 0 || !m_pSwapChain)
	{
		return;
	}

	WaitForGPU();

	for (auto& BackBuffer : m_pBackBuffer)
	{
		BackBuffer.Reset();
	}
	m_pDepthBuffer.Reset();
	m_pDepthHeap.Reset();
	m_pDepthSRVHeap.Reset();

	MyAssert::IsFailed(
		_T("スワップチェーンのバッファーをリサイズ"),
		&IDXGISwapChain4::ResizeBuffers, m_pSwapChain.Get(),
		FrameBufferCount, Width, Height,
		m_SwapChainDesc.Format, m_SwapChainDesc.Flags);

	m_SwapChainDesc.Width = Width;
	m_SwapChainDesc.Height = Height;

	CreateRenderTarget(m_pRenderTargetViewHeap, m_pBackBuffer);
	CreateDepthDesc(m_pDepthBuffer, m_pDepthHeap, m_pDepthSRVHeap);

	// バックバッファが作り直されたため巻き戻り演出用のSRVも張り直す.
	if (m_upFrameRewind) { m_upFrameRewind->RefreshBackBufferSRVs(); }
}

void DirectX12::ResizeSceneColorTarget(UINT Width, UINT Height)
{
	m_pSceneColorBuffer.Reset();


	D3D12_RESOURCE_DESC ColorResourceDesc = CD3DX12_RESOURCE_DESC::Tex2D(
		DXGI_FORMAT_R8G8B8A8_UNORM, Width, Height, 1, 1, 1, 0,
		D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);

	D3D12_CLEAR_VALUE ColorClearValue = {};
	ColorClearValue.Format    = DXGI_FORMAT_R8G8B8A8_UNORM;
	ColorClearValue.Color[0]  = 0.0f;
	ColorClearValue.Color[1]  = 0.0f;
	ColorClearValue.Color[2]  = 0.0f;
	ColorClearValue.Color[3]  = 1.0f;

	D3D12_HEAP_PROPERTIES ColorHeapProperty = {};
	ColorHeapProperty.Type                  = D3D12_HEAP_TYPE_DEFAULT;
	ColorHeapProperty.CPUPageProperty       = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
	ColorHeapProperty.MemoryPoolPreference  = D3D12_MEMORY_POOL_UNKNOWN;

	MyAssert::IsFailed(
		_T("シーンカラーバッファリソースを作成"),
		&ID3D12Device::CreateCommittedResource, m_pDevice12.Get(),
		&ColorHeapProperty,
		D3D12_HEAP_FLAG_NONE,
		&ColorResourceDesc,
		// 毎フレームBeginDraw()の遷移元と一致させるため、PIXEL_SHADER_RESOURCEを初期状態にする
		// (最初のBeginDraw()も含め、常に同じ遷移で扱えるようにするため).
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
		&ColorClearValue,
		IID_PPV_ARGS(m_pSceneColorBuffer.ReleaseAndGetAddressOf()));

	D3D12_DESCRIPTOR_HEAP_DESC RtvHeapDesc = {};
	RtvHeapDesc.NumDescriptors = 1;
	RtvHeapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
	RtvHeapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

	MyAssert::IsFailed(
		_T("シーンカラーバッファ用RTVヒープを作成"),
		&ID3D12Device::CreateDescriptorHeap, m_pDevice12.Get(),
		&RtvHeapDesc,
		IID_PPV_ARGS(m_pSceneColorRTVHeap.ReleaseAndGetAddressOf()));

	D3D12_RENDER_TARGET_VIEW_DESC ColorRtvDesc = {};
	ColorRtvDesc.Format        = DXGI_FORMAT_R8G8B8A8_UNORM;
	ColorRtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;

	m_pDevice12->CreateRenderTargetView(
		m_pSceneColorBuffer.Get(),
		&ColorRtvDesc,
		m_pSceneColorRTVHeap->GetCPUDescriptorHandleForHeapStart());

	m_pSceneColorViewport.reset(new CD3DX12_VIEWPORT(m_pSceneColorBuffer.Get()));
	m_pSceneColorScissorRect.reset(new CD3DX12_RECT(0, 0, static_cast<LONG>(Width), static_cast<LONG>(Height)));

	// ImGuiのSRVヒープ(スロット1)へ直接SRVを作成する(ImGui::Image()から参照できるようにするため).
	D3D12_SHADER_RESOURCE_VIEW_DESC ColorSrvDesc = {};
	ColorSrvDesc.Format                    = DXGI_FORMAT_R8G8B8A8_UNORM;
	ColorSrvDesc.ViewDimension              = D3D12_SRV_DIMENSION_TEXTURE2D;
	ColorSrvDesc.Texture2D.MipLevels        = 1;
	ColorSrvDesc.Shader4ComponentMapping    = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;

	m_pDevice12->CreateShaderResourceView(
		m_pSceneColorBuffer.Get(),
		&ColorSrvDesc,
		m_pImGuiManagerForSceneSrv->GetSceneTextureCpuHandle());

	m_SceneColorWidth = Width;
	m_SceneColorHeight = Height;
}

void DirectX12::ResizeEditorSceneColorTarget(UINT Width, UINT Height)
{
	m_pEditorSceneColorBuffer.Reset();

	D3D12_RESOURCE_DESC ColorResourceDesc = CD3DX12_RESOURCE_DESC::Tex2D(
		DXGI_FORMAT_R8G8B8A8_UNORM, Width, Height, 1, 1, 1, 0,
		D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);

	D3D12_CLEAR_VALUE ColorClearValue = {};
	ColorClearValue.Format    = DXGI_FORMAT_R8G8B8A8_UNORM;
	ColorClearValue.Color[0]  = 0.0f;
	ColorClearValue.Color[1]  = 0.0f;
	ColorClearValue.Color[2]  = 0.0f;
	ColorClearValue.Color[3]  = 1.0f;

	D3D12_HEAP_PROPERTIES ColorHeapProperty = {};
	ColorHeapProperty.Type                  = D3D12_HEAP_TYPE_DEFAULT;
	ColorHeapProperty.CPUPageProperty       = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
	ColorHeapProperty.MemoryPoolPreference  = D3D12_MEMORY_POOL_UNKNOWN;

	MyAssert::IsFailed(
		_T("エディターシーンカラーバッファリソースを作成"),
		&ID3D12Device::CreateCommittedResource, m_pDevice12.Get(),
		&ColorHeapProperty,
		D3D12_HEAP_FLAG_NONE,
		&ColorResourceDesc,
		// 毎フレームBeginEditorScenePass()の遷移元と一致させるため、PIXEL_SHADER_RESOURCEを初期状態にする.
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
		&ColorClearValue,
		IID_PPV_ARGS(m_pEditorSceneColorBuffer.ReleaseAndGetAddressOf()));

	D3D12_DESCRIPTOR_HEAP_DESC RtvHeapDesc = {};
	RtvHeapDesc.NumDescriptors = 1;
	RtvHeapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
	RtvHeapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

	MyAssert::IsFailed(
		_T("エディターシーンカラーバッファ用RTVヒープを作成"),
		&ID3D12Device::CreateDescriptorHeap, m_pDevice12.Get(),
		&RtvHeapDesc,
		IID_PPV_ARGS(m_pEditorSceneColorRTVHeap.ReleaseAndGetAddressOf()));

	D3D12_RENDER_TARGET_VIEW_DESC ColorRtvDesc = {};
	ColorRtvDesc.Format        = DXGI_FORMAT_R8G8B8A8_UNORM;
	ColorRtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;

	m_pDevice12->CreateRenderTargetView(
		m_pEditorSceneColorBuffer.Get(),
		&ColorRtvDesc,
		m_pEditorSceneColorRTVHeap->GetCPUDescriptorHandleForHeapStart());

	m_pEditorSceneColorViewport.reset(new CD3DX12_VIEWPORT(m_pEditorSceneColorBuffer.Get()));
	m_pEditorSceneColorScissorRect.reset(new CD3DX12_RECT(0, 0, static_cast<LONG>(Width), static_cast<LONG>(Height)));

	// ImGuiのSRVヒープ(スロット2)へ直接SRVを作成する(ImGui::Image()から参照できるようにするため).
	D3D12_SHADER_RESOURCE_VIEW_DESC ColorSrvDesc = {};
	ColorSrvDesc.Format                    = DXGI_FORMAT_R8G8B8A8_UNORM;
	ColorSrvDesc.ViewDimension              = D3D12_SRV_DIMENSION_TEXTURE2D;
	ColorSrvDesc.Texture2D.MipLevels        = 1;
	ColorSrvDesc.Shader4ComponentMapping    = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;

	m_pDevice12->CreateShaderResourceView(
		m_pEditorSceneColorBuffer.Get(),
		&ColorSrvDesc,
		m_pImGuiManagerForEditorSrv->GetEditorSceneTextureCpuHandle());

	// 深度バッファはカラーと常に同サイズで使う(カメラの違う2パスで使い回さない).
	ResizeEditorDepthTarget(Width, Height);

	m_EditorSceneColorWidth = Width;
	m_EditorSceneColorHeight = Height;
}

void DirectX12::ResizeEditorDepthTarget(UINT Width, UINT Height)
{
	m_pEditorDepthBuffer.Reset();
	m_pEditorDepthHeap.Reset();

	D3D12_RESOURCE_DESC DepthResourceDesc =
		CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R32_TYPELESS,
		Width, Height);
	DepthResourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

	D3D12_HEAP_PROPERTIES DepthHeapProperty = {};
	DepthHeapProperty.Type = D3D12_HEAP_TYPE_DEFAULT;
	DepthHeapProperty.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
	DepthHeapProperty.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;

	m_DepthClearValue.DepthStencil.Depth = 1.0f;
	m_DepthClearValue.Format = DXGI_FORMAT_D32_FLOAT;

	MyAssert::IsFailed(
		_T("エディター深度バッファリソースを作成"),
		&ID3D12Device::CreateCommittedResource, m_pDevice12.Get(),
		&DepthHeapProperty,
		D3D12_HEAP_FLAG_NONE,
		&DepthResourceDesc,
		D3D12_RESOURCE_STATE_DEPTH_WRITE,
		&m_DepthClearValue,
		IID_PPV_ARGS(m_pEditorDepthBuffer.ReleaseAndGetAddressOf()));

	D3D12_DESCRIPTOR_HEAP_DESC DsvHeapDesc = {};
	DsvHeapDesc.NumDescriptors = 1;
	DsvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
	DsvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

	MyAssert::IsFailed(
		_T("エディター深度ステンシルビュー用のデスクリプタヒープを作成"),
		&ID3D12Device::CreateDescriptorHeap, m_pDevice12.Get(),
		&DsvHeapDesc,
		IID_PPV_ARGS(m_pEditorDepthHeap.ReleaseAndGetAddressOf()));

	D3D12_DEPTH_STENCIL_VIEW_DESC DsvDesc = {};
	DsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
	DsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
	DsvDesc.Flags = D3D12_DSV_FLAG_NONE;

	m_pDevice12->CreateDepthStencilView(
		m_pEditorDepthBuffer.Get(),
		&DsvDesc,
		m_pEditorDepthHeap->GetCPUDescriptorHandleForHeapStart());
}

// 並列記録を開始する.
bool DirectX12::BeginParallelRecording(UINT Slot)
{
	if (Slot >= ParallelRecordSlotCount || !m_pParallelCmdLists[Slot]) { return false; }
	if (tls_pRecordingParallelCmdList != nullptr) { return false; } // 同一スレッドの二重開始は不備.

	tls_pRecordingParallelCmdList = m_pParallelCmdLists[Slot].Get();
	return true;
}

// 並列記録を完了する.
void DirectX12::EndParallelRecording()
{
	if (tls_pRecordingParallelCmdList == nullptr) { return; }

	// 対応するスロットを逆引きしてCloseし、EndDraw()のバッチ対象へ登録する.
	for (UINT Slot = 0; Slot < ParallelRecordSlotCount; ++Slot)
	{
		if (m_pParallelCmdLists[Slot].Get() == tls_pRecordingParallelCmdList)
		{
			tls_pRecordingParallelCmdList->Close();
			m_bParallelSlotClosed[Slot] = true;
			break;
		}
	}
	tls_pRecordingParallelCmdList = nullptr;
}

// メインパス後半のコマンドリストへ記録先を切り替える.
void DirectX12::SwitchToDeferredMainList()
{
	constexpr UINT DeferredIndex = RenderBatchOrder::MainDeferred;

	// 前半(インデックス0)以外から呼ばれた場合は何もしない(二重切替防止).
	if (m_ActiveMainListIndex != RenderBatchOrder::MainFirst) { return; }

	m_bMainListClosed[m_ActiveMainListIndex] = m_pCmdLists[m_ActiveMainListIndex]->Close() == S_OK;
	m_ActiveMainListIndex = DeferredIndex;
	// コマンドリストは独立しているため、後半リストにも描画先を設定する.
	RestoreMainRenderTargets();
}

// 現在の記録先を返す(並列記録中のスレッドは専用リスト、それ以外はアクティブなメインリスト.
// GetCommandList()と同じ解決規則. RestoreMainRenderTargets()等がワーカースレッドから
// 呼ばれた際に共有のメインリストへ誤って書き込むのを防ぐため、ここでTLSを見る必要がある).
ID3D12GraphicsCommandList* DirectX12::CurrentMainCmdList()
{
	if (tls_pRecordingParallelCmdList != nullptr) {
		return tls_pRecordingParallelCmdList;
	}
	return m_pCmdLists[m_ActiveMainListIndex].Get();
}

void DirectX12::EndDraw()
{
	// 終端リストへPRESENT遷移とクエリ解決を記録する(全リストの中で最後に実行される).
	ID3D12GraphicsCommandList* p_final_list = m_pCmdLists[RenderBatchOrder::MainFinal].Get();
	m_ActiveMainListIndex = RenderBatchOrder::MainFinal;
	Profiler::Instance().GpuEnd("GPU:Frame");

	auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(m_pBackBuffer[m_FrameIndex].Get(),
		D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);

	p_final_list->ResourceBarrier(1, &barrier);

	// 記録されたタイムスタンプクエリを読み取りバッファへ解決する(Close前に行う).
	ResolveGpuQueries();

	p_final_list->Close();
	m_bMainListClosed[RenderBatchOrder::MainFinal] = true;

	// 未Closeのメインリストを閉じる(並列記録へ切り替えなかったフレームでは前半/後半がここで閉じる).
	for (UINT i = 0; i < MainListCount; ++i)
	{
		if (!m_bMainListClosed[i])
		{
			m_pCmdLists[i]->Close();
			m_bMainListClosed[i] = true;
		}
	}

	// 記録しなかったリストも、次フレームのReset前に閉じる.
	for (UINT slot = 0; slot < ParallelRecordSlotCount; ++slot) {
		if (!m_bParallelSlotClosed[slot]) {
			MyAssert::IsFailed(_T("未使用の並列コマンドリストを閉じる"),
				&ID3D12GraphicsCommandList::Close, m_pParallelCmdLists[slot].Get());
		}
	}

	// 全コマンドリストを実行順(RenderBatchOrder::Build()の規則)に並べ、
	// 1回のExecuteCommandLists()へまとめて渡す(仕様: 待ち合わせ後に一括実行).
	const std::vector<UINT> ExecuteOrder = RenderBatchOrder::Build(m_bParallelSlotClosed, ParallelRecordSlotCount);

	ID3D12CommandList* CmdListsToExecute[MainListCount + ParallelRecordSlotCount] = {};
	UINT NumLists = 0;
	for (UINT Id : ExecuteOrder)
	{
		switch (Id)
		{
			case RenderBatchOrder::MainFirst:    { CmdListsToExecute[NumLists++] = m_pCmdLists[RenderBatchOrder::MainFirst].Get(); break; }
			case RenderBatchOrder::MainDeferred: { CmdListsToExecute[NumLists++] = m_pCmdLists[RenderBatchOrder::MainDeferred].Get(); break; }
			case RenderBatchOrder::MainFinal:    { CmdListsToExecute[NumLists++] = m_pCmdLists[RenderBatchOrder::MainFinal].Get(); break; }
			default:                             { CmdListsToExecute[NumLists++] = m_pParallelCmdLists[Id - RenderBatchOrder::ParallelBase].Get(); break; }
		}
	}

	// 完了フェンスを発行できない場合は待機へ進ませない.
	const auto terminate_graphics_submission = [this](const char* p_operation, HRESULT result)
	{
		const HRESULT device_removed_reason = m_pDevice12->GetDeviceRemovedReason();
		char message[256] = {};
		sprintf_s(message, "DirectX12::EndDraw %s failed. HRESULT=0x%08lX Slot=%u FenceValue=%llu DeviceRemovedReason=0x%08lX\n",
			p_operation,
			static_cast<unsigned long>(result),
			static_cast<unsigned int>(m_FrameIndex),
			static_cast<unsigned long long>(m_FenceValue),
			static_cast<unsigned long>(device_removed_reason));
		OutputDebugStringA(message);
		std::terminate();
	};

#if _DEBUG
	// 3行は1フレームの計測組で、単独の完了時刻ではない.
	const bool present_trace_on = GetPresentWaitTrace().IsEnabled();
	const unsigned int present_trace_slot = m_FrameIndex;
	std::chrono::steady_clock::time_point exec_begin{};
	std::chrono::steady_clock::time_point exec_end{};
	std::chrono::steady_clock::time_point present_end{};
	std::chrono::steady_clock::time_point signal_end{};
	LARGE_INTEGER qpc_execute_begin = {};
	LARGE_INTEGER qpc_execute_end = {};
	LARGE_INTEGER qpc_present_end = {};
	LARGE_INTEGER qpc_signal_end = {};
	unsigned long long present_completed_before = 0;
	if (present_trace_on) {
		exec_begin = std::chrono::steady_clock::now();
		if (m_pFence.Get() != nullptr) { present_completed_before = m_pFence->GetCompletedValue(); }
		if (!::QueryPerformanceCounter(&qpc_execute_begin)) { qpc_execute_begin.QuadPart = 0; }
	}
	m_pCmdQueue->ExecuteCommandLists(NumLists, CmdListsToExecute);
	if (present_trace_on) {
		exec_end = std::chrono::steady_clock::now();
		if (!::QueryPerformanceCounter(&qpc_execute_end)) { qpc_execute_end.QuadPart = 0; }
	}
	// SwapChain の Present を呼び出す (ここで一度だけ行われる)
	HRESULT present_trace_hr = m_pSwapChain->Present(GetPresentSyncIntervalForCompare(), 0);
	if (present_trace_on) {
		present_end = std::chrono::steady_clock::now();
		if (!::QueryPerformanceCounter(&qpc_present_end)) { qpc_present_end.QuadPart = 0; }
	}
	if (FAILED(present_trace_hr)) {
		terminate_graphics_submission("Present", present_trace_hr);
	}
	// このフレームの完了を示すフェンス値を発行するだけで、ここでは待たない.
	// (待つのは次にこのバックバッファ番号(m_FrameIndex)を使うBeginDraw()の役目.
	// そちらは通常FrameBufferCountフレーム分後なので、実質待たずに済むことがほとんど).
	HRESULT signal_trace_hr = m_pCmdQueue->Signal(m_pFence.Get(), ++m_FenceValue);
	if (present_trace_on) {
		signal_end = std::chrono::steady_clock::now();
		if (!::QueryPerformanceCounter(&qpc_signal_end)) { qpc_signal_end.QuadPart = 0; }
	}
	if (FAILED(signal_trace_hr)) {
		terminate_graphics_submission("Signal", signal_trace_hr);
	}
	m_FrameFenceValues[m_FrameIndex] = m_FenceValue;
	if (present_trace_on) {
		unsigned long long present_completed_after = 0;
		if (m_pFence.Get() != nullptr) { present_completed_after = m_pFence->GetCompletedValue(); }
		const unsigned long long trace_slot = static_cast<unsigned long long>(present_trace_slot);
		const unsigned long long trace_target = static_cast<unsigned long long>(m_FenceValue);
		const double exec_ms = std::chrono::duration<double, std::milli>(exec_end - exec_begin).count();
		const double present_ms = std::chrono::duration<double, std::milli>(present_end - exec_end).count();
		const double signal_ms = std::chrono::duration<double, std::milli>(signal_end - present_end).count();
		PresentWaitTrace& trace = GetPresentWaitTrace();
		trace.Append("queue_execute", trace_slot, exec_ms, trace_target, present_completed_before, present_completed_after, -1, -1,
			qpc_execute_begin.QuadPart, qpc_execute_end.QuadPart);
		trace.Append("present", trace_slot, present_ms, trace_target, present_completed_before, present_completed_after, static_cast<long long>(present_trace_hr), -1,
			qpc_execute_end.QuadPart, qpc_present_end.QuadPart);
		trace.Append("frame_signal", trace_slot, signal_ms, trace_target, present_completed_before, present_completed_after, -1, static_cast<long long>(signal_trace_hr),
			qpc_present_end.QuadPart, qpc_signal_end.QuadPart);
	}
#else
	m_pCmdQueue->ExecuteCommandLists(NumLists, CmdListsToExecute);

	// SwapChain の Present を呼び出す (ここで一度だけ行われる)
	const HRESULT present_hr = m_pSwapChain->Present(GetPresentSyncIntervalForCompare(), 0);
	if (FAILED(present_hr)) {
		terminate_graphics_submission("Present", present_hr);
	}

	// このフレームの完了を示すフェンス値を発行するだけで、ここでは待たない.
	// (待つのは次にこのバックバッファ番号(m_FrameIndex)を使うBeginDraw()の役目.
	// そちらは通常FrameBufferCountフレーム分後なので、実質待たずに済むことがほとんど).
	const HRESULT signal_hr = m_pCmdQueue->Signal(m_pFence.Get(), ++m_FenceValue);
	if (FAILED(signal_hr)) {
		terminate_graphics_submission("Signal", signal_hr);
	}
	m_FrameFenceValues[m_FrameIndex] = m_FenceValue;
#endif
}

// スワップチェーンを取得.
const MyComPtr<IDXGISwapChain4> DirectX12::GetSwapChain()
{
	return m_pSwapChain;
}

// GPUタイムスタンプクエリ用のヒープと読み取りバッファを作成する.
void DirectX12::CreateGpuQueryResources()
{
	// タイムスタンプクエリヒープ(バックバッファ数フレーム分のスロット).
	D3D12_QUERY_HEAP_DESC query_heap_desc = {};
	query_heap_desc.Type          = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
	query_heap_desc.Count         = MaxGpuTimestamps * FrameBufferCount;
	query_heap_desc.NodeMask      = 0;

	if (FAILED(m_pDevice12->CreateQueryHeap(&query_heap_desc, IID_PPV_ARGS(m_pGpuQueryHeap.ReleaseAndGetAddressOf())))) {
		return; // 非対応環境ではプロファイラのGPU計測を無効化するだけで続行.
	}

	// 解決結果の読み取りバッファ(読み取り型ヒープにマップしたまま使う).
	const UINT64 readback_size = static_cast<UINT64>(sizeof(std::uint64_t)) * MaxGpuTimestamps * FrameBufferCount;
	auto readback_desc = CD3DX12_RESOURCE_DESC::Buffer(readback_size);
	auto readback_heap = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_READBACK);

	if (FAILED(m_pDevice12->CreateCommittedResource(&readback_heap, D3D12_HEAP_FLAG_NONE, &readback_desc,
		D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(m_pGpuQueryReadback.ReleaseAndGetAddressOf())))) {
		m_pGpuQueryHeap.Reset();
		return;
	}

	if (FAILED(m_pGpuQueryReadback->Map(0, nullptr, reinterpret_cast<void**>(&m_pMappedGpuQueries)))) {
		m_pGpuQueryHeap.Reset();
		m_pGpuQueryReadback.Reset();
		return;
	}

	if (FAILED(m_pCmdQueue->GetTimestampFrequency(&m_GpuTimestampFrequency))) {
		m_GpuTimestampFrequency = 0;
	}
}

// タイムスタンプの記録を積む.
void DirectX12::WriteGpuTimestamp(UINT IndexInFrame)
{
	if (!IsGpuProfilingAvailable() || IndexInFrame >= MaxGpuTimestamps) { return; }
	const UINT bit = 1u << IndexInFrame;
	if ((m_GpuTimestampMask & bit) != 0) {
		m_GpuDuplicateTimestampMask |= bit;
		return;
	}
	CurrentMainCmdList()->EndQuery(m_pGpuQueryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP,
		m_FrameIndex * MaxGpuTimestamps + IndexInFrame);
	m_GpuTimestampMask |= bit;
}

// 未記録のクエリは解決しない. 出力先オフセットは要素数ではなくバイト数.
void DirectX12::ResolveGpuQueries()
{
	if (!IsGpuProfilingAvailable()) { return; }
	for (UINT index = 0; index < MaxGpuTimestamps; ++index) {
		if ((m_GpuTimestampMask & (1u << index)) == 0) { continue; }
		const UINT query_index = m_FrameIndex * MaxGpuTimestamps + index;
		CurrentMainCmdList()->ResolveQueryData(m_pGpuQueryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP,
			query_index, 1, m_pGpuQueryReadback.Get(),
			static_cast<UINT64>(query_index) * sizeof(std::uint64_t));
	}
	m_ResolvedGpuTimestampMasks[m_FrameIndex] = m_GpuTimestampMask;
	m_ResolvedGpuDuplicateMasks[m_FrameIndex] = m_GpuDuplicateTimestampMask;
}

// BeginDraw後、次のGPU投入前に前回の同じバックバッファの結果を読む.
float DirectX12::ReadGpuMilliseconds(UINT StartIndexInFrame, UINT EndIndexInFrame) const
{
	if (!IsGpuProfilingAvailable()) { return GpuTimingUnavailable; }
	if (StartIndexInFrame >= MaxGpuTimestamps || EndIndexInFrame >= MaxGpuTimestamps ||
		StartIndexInFrame == EndIndexInFrame) { return GpuTimingInvalid; }
	const UINT64 completed = m_pFence->GetCompletedValue();
	if (completed == UINT64_MAX) { return GpuTimingInvalid; }
	if (m_FrameFenceValues[m_FrameIndex] == 0 || completed < m_FrameFenceValues[m_FrameIndex]) {
		return GpuTimingPending;
	}
	const UINT pair_mask = (1u << StartIndexInFrame) | (1u << EndIndexInFrame);
	const UINT recorded = m_ResolvedGpuTimestampMasks[m_FrameIndex] & pair_mask;
	if (recorded == 0) { return GpuTimingNotRecorded; }
	if (recorded != pair_mask || (m_ResolvedGpuDuplicateMasks[m_FrameIndex] & pair_mask) != 0) {
		return GpuTimingInvalid;
	}
	const std::uint64_t start = m_pMappedGpuQueries[m_FrameIndex * MaxGpuTimestamps + StartIndexInFrame];
	const std::uint64_t end = m_pMappedGpuQueries[m_FrameIndex * MaxGpuTimestamps + EndIndexInFrame];
	if (start == 0 || end < start) { return GpuTimingInvalid; }
#if _DEBUG
	GetGpuClockCorrelationTrace().Record(m_pCmdQueue.Get(), m_FrameIndex, m_FrameFenceValues[m_FrameIndex], completed,
		StartIndexInFrame, EndIndexInFrame, static_cast<unsigned long long>(start), static_cast<unsigned long long>(end),
		m_GpuTimestampFrequency);
#endif
	return static_cast<float>(static_cast<double>(end - start) / static_cast<double>(m_GpuTimestampFrequency) * 1000.0);
}
// DirectX12デバイスを取得.
const MyComPtr<ID3D12Device> DirectX12::GetDevice()
{
	return m_pDevice12;
}

// コマンドリストを取得(並列記録中のスレッドは専用リスト、それ以外は現在のメインリスト).
const MyComPtr<ID3D12GraphicsCommandList> DirectX12::GetCommandList()
{
	if (tls_pRecordingParallelCmdList != nullptr) {
		return MyComPtr<ID3D12GraphicsCommandList>(tls_pRecordingParallelCmdList);
	}
	return m_pCmdLists[m_ActiveMainListIndex];
}

// テクスチャを取得.
MyComPtr<ID3D12Resource> DirectX12::GetTextureByPath(const char* texpath, const CpuTextureData* Prepared)
{
	if (!texpath || !texpath[0]) { return {}; }
	++m_TextureCacheStats.Requests;
	const auto alias = m_TexturePathAliases.find(texpath);
	if (alias != m_TexturePathAliases.end()) {
		++m_TextureCacheStats.Hits;
		return *alias->second;
	}
	std::wstring key = MakeTextureCacheKey(texpath);
	const auto found = m_ResourceTable.find(key);
	if (found != m_ResourceTable.end()) {
		m_TexturePathAliases.emplace(texpath, &found->second);
		++m_TextureCacheStats.Hits;
		return found->second;
	}
	MyComPtr<ID3D12Resource> texture = CreateTextureFromFile(texpath, Prepared);
	if (texture) {
		++m_TextureCacheStats.Uploads;
		++m_TextureCacheStats.CachedTextures;
		const D3D12_RESOURCE_DESC desc = texture->GetDesc();
		const auto allocation = m_pDevice12->GetResourceAllocationInfo(0, 1, &desc);
		if (allocation.SizeInBytes != UINT64_MAX) {
			m_TextureCacheStats.CachedAllocationBytes += allocation.SizeInBytes;
		}
	}
	else { ++m_TextureCacheStats.Failures; }
	// 欠損画像もシーン中は再試行しない. パス表記は同じリソース表の要素を参照する.
	const auto entry = m_ResourceTable.emplace(std::move(key), std::move(texture)).first;
	m_TexturePathAliases.emplace(texpath, &entry->second);
	return entry->second;
}

std::wstring DirectX12::MakeTextureCacheKey(const char* Path)
{
	const std::filesystem::path path{ MyString::StringToWString(Path) };
	std::error_code error;
	const auto canonical = std::filesystem::weakly_canonical(path, error);
	return error ? std::filesystem::absolute(path).lexically_normal().native() : canonical.native();
}

void DirectX12::ClearTextureCacheAfterGpuIdle() noexcept
{
	m_TexturePathAliases.clear();
	m_ResourceTable.clear();
	m_TextureCacheStats.CachedTextures = 0;
	m_TextureCacheStats.CachedAllocationBytes = 0;
	++m_TextureCacheStats.Clears;
}

// コンピュートキューからフェンスをシグナルする(Async Compute).
UINT64 DirectX12::SignalComputeFence()
{
	const UINT64 target = m_ComputeFenceValue + 1;
	if (FAILED(m_cpComputeQueue->Signal(m_pComputeFence.Get(), target))) {
		// 完了を追跡できない送信済み資源を解放せずに終了する.
		OutputDebugStringA("DirectX12::SignalComputeFence: Signal failed.\n");
		std::terminate();
	}
	m_ComputeFenceValue = target;
	return target;
}

// グラフィックスキューへコンピュート完了待ちを挿入する(キュー間同期).
void DirectX12::GraphicsWaitComputeFence(UINT64 Value)
{
	if (Value == 0) { return; }
	if (FAILED(m_pCmdQueue->Wait(m_pComputeFence.Get(), Value))) {
		OutputDebugStringA("DirectX12::GraphicsWaitComputeFence: Wait failed.\n");
		std::terminate();
	}
}
// GPUの完了待ち.
void DirectX12::WaitForGPU()
{
#if _DEBUG
	// slotは直近のm_FrameIndexで、BeginDraw前の現行番号とは限らない.
	const bool trace_on = GetPresentWaitTrace().IsEnabled();
	const unsigned int trace_slot = m_FrameIndex;
	std::chrono::steady_clock::time_point begin{};
	UINT64 completed_before = 0;
	if (trace_on) {
		begin = std::chrono::steady_clock::now();
		if (m_pFence.Get() != nullptr) { completed_before = m_pFence->GetCompletedValue(); }
	}
#endif

	const HRESULT signal_hr = m_pCmdQueue->Signal(m_pFence.Get(), ++m_FenceValue);
	if (FAILED(signal_hr)) {
		char message[256]{};
		sprintf_s(message, "DirectX12::WaitForGPU: Signal failed. Target=%llu HRESULT=0x%08lX\n",
			static_cast<unsigned long long>(m_FenceValue), static_cast<unsigned long>(signal_hr));
		OutputDebugStringA(message);
		std::terminate();
	}

	WaitFenceOrTerminateOnDeviceLoss(m_pFence.Get(), m_hFenceEvent, m_FenceValue);

#if _DEBUG
	if (trace_on) {
		const UINT64 completed_after = m_pFence->GetCompletedValue();
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
		GetPresentWaitTrace().Append("explicit_gpu", trace_slot, ms, m_FenceValue, completed_before, completed_after,
			-1, static_cast<long long>(signal_hr));
	}
#endif
}

// 提出済みの描画を待つ.
void DirectX12::WaitForSubmittedGraphics()
{
	if (m_FenceValue == 0) { return; }
	WaitFenceOrTerminateOnDeviceLoss(m_pFence.Get(), m_hFenceEvent, m_FenceValue);
}

// FenceがTargetValueへ到達するまで待つ(BeginDraw/WaitForGPU/UploadBufferSync共通. 詳細はヘッダのコメント参照).
void DirectX12::WaitFenceOrTerminateOnDeviceLoss(ID3D12Fence* Fence, HANDLE Event, UINT64 TargetValue)
{
	// 完了確認できない場合は資源を再利用しない.
	if (Fence == nullptr || Event == nullptr || Event == INVALID_HANDLE_VALUE) {
		char message[256] = {};
		sprintf_s(message, "WaitFenceOrTerminateOnDeviceLoss: invalid fence/event. Fence=%p Event=%p Target=%llu\n",
			static_cast<const void*>(Fence), Event, static_cast<unsigned long long>(TargetValue));
		OutputDebugStringA(message);
		std::terminate();
	}

	// デバイスロスト時の値を完了として扱わない.
	const auto read_completed_value = [this, Fence]() {
		const UINT64 completed = Fence->GetCompletedValue();
		if (completed == UINT64_MAX) {
			const HRESULT reason = m_pDevice12->GetDeviceRemovedReason();
			char message[256]{};
			sprintf_s(message, "WaitFenceOrTerminateOnDeviceLoss: GPU device removed. DeviceRemovedReason=0x%08lX\n",
				static_cast<unsigned long>(reason));
			OutputDebugStringA(message);
			std::terminate();
		}
		return completed;
	};
	if (read_completed_value() >= TargetValue) { return; }

#if _DEBUG
	// 関数全体の時間だけでは登録API/イベント待機/CPU復帰遅延を分離できないため、その区間も残す.
	FenceWaitDetailTrace& fence_detail = GetFenceWaitDetailTrace();
	const bool fence_detail_on = fence_detail.IsEnabled();
	long long fence_register_begin = 0;
	long long fence_register_end = 0;
	if (fence_detail_on) { fence_register_begin = fence_detail.BeginRegister(); }
	const HRESULT fence_register_hr = Fence->SetEventOnCompletion(TargetValue, Event);
	if (fence_detail_on) { fence_register_end = fence_detail.EndRegister(); }
#else
	const HRESULT fence_register_hr = Fence->SetEventOnCompletion(TargetValue, Event);
#endif

	if (FAILED(fence_register_hr)) {
		char message[256] = {};
		sprintf_s(message, "WaitFenceOrTerminateOnDeviceLoss: SetEventOnCompletion failed. Target=%llu HRESULT=0x%08lX\n",
			static_cast<unsigned long long>(TargetValue), static_cast<unsigned long>(fence_register_hr));
		OutputDebugStringA(message);
#if _DEBUG
		if (fence_detail_on) {
			fence_detail.Record(TargetValue, fence_register_begin, fence_register_end,
				0, static_cast<long long>(WAIT_FAILED), static_cast<long long>(fence_register_hr));
		}
#endif
		std::terminate();
	}

	constexpr DWORD kFenceWaitTimeoutMs = 5000;
	DWORD fence_wait_result = WAIT_OBJECT_0;
#if _DEBUG
	unsigned long long fence_wait_calls = 0;
#endif
	for (;;)
	{
#if _DEBUG
		++fence_wait_calls;
#endif
		fence_wait_result = WaitForSingleObject(Event, kFenceWaitTimeoutMs);
		if (fence_wait_result == WAIT_OBJECT_0) {
			if (read_completed_value() < TargetValue) {
				OutputDebugStringA("WaitFenceOrTerminateOnDeviceLoss: event signaled before the target fence value.\n");
				std::terminate();
			}
			break;
		}

		if (fence_wait_result == WAIT_TIMEOUT)
		{
			const HRESULT device_removed_reason = m_pDevice12->GetDeviceRemovedReason();
			if (device_removed_reason != S_OK)
			{
				char message[256] = {};
				sprintf_s(message, "WaitFenceOrTerminateOnDeviceLoss: GPU device removed. DeviceRemovedReason=0x%08lX\n",
					static_cast<unsigned long>(device_removed_reason));
				OutputDebugStringA(message);

				// 通常のフェンス値はデバイスロスト後は二度と到達しないため、
				// INFINITEで待ち続けると無応答のまま永久ハングする(実際に発生した既知の不具合).
				// 復旧処理は未実装のため、既存のCrashDumpHandlerでダンプを残して終了する.
				std::terminate();
			}

			// デバイスは生きているが単に重い(GPU負荷/ドライバ処理待ち)場合は待ち直す.
			OutputDebugString(L"WaitFenceOrTerminateOnDeviceLoss: fence wait exceeded 5s, device alive, retrying...\n");
			continue;
		}

		// 他のAPIで上書きされる前に退避する.
		DWORD wait_error = 0;
		if (fence_wait_result == WAIT_FAILED) { wait_error = GetLastError(); }
		char message[256] = {};
		sprintf_s(message, "WaitFenceOrTerminateOnDeviceLoss: fence wait did not complete. Target=%llu WaitResult=0x%08lX LastError=0x%08lX\n",
			static_cast<unsigned long long>(TargetValue), static_cast<unsigned long>(fence_wait_result), static_cast<unsigned long>(wait_error));
		OutputDebugStringA(message);
#if _DEBUG
		if (fence_detail_on) {
			fence_detail.Record(TargetValue, fence_register_begin, fence_register_end,
				fence_wait_calls, static_cast<long long>(fence_wait_result), static_cast<long long>(fence_register_hr));
		}
#endif
		std::terminate();
	}

#if _DEBUG
	if (fence_detail_on) {
		fence_detail.Record(TargetValue, fence_register_begin, fence_register_end,
			fence_wait_calls, static_cast<long long>(fence_wait_result), static_cast<long long>(fence_register_hr));
	}
#endif
}

// DXGIの生成.
void DirectX12::CreateDXGIFactory(MyComPtr<IDXGIFactory6>& DxgiFactory)
{
#ifdef _DEBUG
	//HRESULT result = CreateDXGIFactory2(DXGI_CREATE_FACTORY_DEBUG, IID_PPV_ARGS(DxgiFactory.ReleaseAndGetAddressOf()));

	MyAssert::IsFailed(
		_T("DXGIの生成"),
		&CreateDXGIFactory2,
		DXGI_CREATE_FACTORY_DEBUG,			// デバッグモード.
		IID_PPV_ARGS(DxgiFactory.ReleaseAndGetAddressOf()));		// (Out)DXGI.
#else // _DEBUG
	MyAssert::IsFailed(
		_T("DXGIの生成"),
		&CreateDXGIFactory1,
		IID_PPV_ARGS(m_pDxgiFactory.ReleaseAndGetAddressOf()));
#endif

	// フィーチャレベル列挙.
	D3D_FEATURE_LEVEL Levels[] = {
		D3D_FEATURE_LEVEL_12_2,
		D3D_FEATURE_LEVEL_12_1,
		D3D_FEATURE_LEVEL_12_0,
		D3D_FEATURE_LEVEL_11_1,
		D3D_FEATURE_LEVEL_11_0,
		D3D_FEATURE_LEVEL_10_1,
		D3D_FEATURE_LEVEL_10_0,
		D3D_FEATURE_LEVEL_9_3,
		D3D_FEATURE_LEVEL_9_2,
		D3D_FEATURE_LEVEL_9_1,
	};

	HRESULT Ret = S_OK;
	D3D_FEATURE_LEVEL FeatureLevel;

	for (auto Lv: Levels)
	{
		// DirectX12を実体化.
		if (D3D12CreateDevice(
			FindAdapter(L"NVIDIA"),				// グラボを選択.
			Lv,									// フィーチャーレベル.
			IID_PPV_ARGS(m_pDevice12.ReleaseAndGetAddressOf())) == S_OK)// (Out)Direct12.
		{
			// フィーチャーレベル.
			FeatureLevel = Lv;
			break;
		}
	}

}

// コマンド類の生成.
void DirectX12::CreateCommandObject(
	MyComPtr<ID3D12CommandQueue>&		CmdQueue)
{
	m_hFenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);

	// バックバッファの数だけコマンドアロケータを用意する(1フレーム1つだと、
	// Presentの直後に毎回GPUの完了を待たないとReset()できず、CPU/GPUが完全に直列化されてしまう).
	// メイン側は前半/後半/終端の3本分、並列側はスロット数ぶん(同じくフレーム単位で使い回す).
	for (UINT i = 0; i < FrameBufferCount; ++i) {
		for (UINT ListIdx = 0; ListIdx < MainListCount; ++ListIdx) {
			MyAssert::IsFailed(
				_T("コマンドリストアロケーターの生成(メイン)"),
				&ID3D12Device::CreateCommandAllocator, m_pDevice12.Get(),
				D3D12_COMMAND_LIST_TYPE_DIRECT,			// 作成するコマンドアロケータの種類.
				IID_PPV_ARGS(m_pCmdAllocators[i][ListIdx].ReleaseAndGetAddressOf()));		// (Out) コマンドアロケータ.
		}

		for (UINT Slot = 0; Slot < ParallelRecordSlotCount; ++Slot) {
			MyAssert::IsFailed(
				_T("コマンドリストアロケーターの生成(並列)"),
				&ID3D12Device::CreateCommandAllocator, m_pDevice12.Get(),
				D3D12_COMMAND_LIST_TYPE_DIRECT,
				IID_PPV_ARGS(m_pParallelCmdAllocators[i][Slot].ReleaseAndGetAddressOf()));
		}
	}

	for (UINT ListIdx = 0; ListIdx < MainListCount; ++ListIdx) {
		MyAssert::IsFailed(
			_T("コマンドリストの生成(メイン)"),
			&ID3D12Device::CreateCommandList, m_pDevice12.Get(),
			0,									// 単一のGPU操作の場合は0.
			D3D12_COMMAND_LIST_TYPE_DIRECT,		// 作成するコマンド リストの種類.
			m_pCmdAllocators[0][ListIdx].Get(),	// アロケータへのポインタ(最初のフレームで使う分).
			nullptr,							// ダミーの初期パイプラインが設定される?
			IID_PPV_ARGS(m_pCmdLists[ListIdx].ReleaseAndGetAddressOf()));				// (Out) コマンドリスト.
		MyAssert::IsFailed(_T("初回コマンドリストを閉じる(メイン)"),
			&ID3D12GraphicsCommandList::Close, m_pCmdLists[ListIdx].Get());
	}

	for (UINT Slot = 0; Slot < ParallelRecordSlotCount; ++Slot) {
		MyAssert::IsFailed(
			_T("コマンドリストの生成(並列)"),
			&ID3D12Device::CreateCommandList, m_pDevice12.Get(),
			0,
			D3D12_COMMAND_LIST_TYPE_DIRECT,
			m_pParallelCmdAllocators[0][Slot].Get(),
			nullptr,
			IID_PPV_ARGS(m_pParallelCmdLists[Slot].ReleaseAndGetAddressOf()));
		MyAssert::IsFailed(_T("初回コマンドリストを閉じる(並列)"),
			&ID3D12GraphicsCommandList::Close, m_pParallelCmdLists[Slot].Get());
	}

	// コマンドキュー構造体の作成.
	D3D12_COMMAND_QUEUE_DESC CmdQueueDesc = {};
	CmdQueueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;				// タイムアウトなし.
	CmdQueueDesc.NodeMask = 0;										// アダプターを一つしか使わないときは0でいい.
	CmdQueueDesc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;	// プライオリティは特に指定なし.
	CmdQueueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;				// コマンドリストと合わせる.

	MyAssert::IsFailed(
		_T("キューの作成"),
		&ID3D12Device::CreateCommandQueue, m_pDevice12.Get(),
		&CmdQueueDesc,
		IID_PPV_ARGS(CmdQueue.ReleaseAndGetAddressOf()));

	// 非同期コンピュートキュー(グラフィックスキューと並行実行用. Async Compute).
	D3D12_COMMAND_QUEUE_DESC ComputeQueueDesc = CmdQueueDesc;
	ComputeQueueDesc.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;

	MyAssert::IsFailed(
		_T("コンピュートキューの作成"),
		&ID3D12Device::CreateCommandQueue, m_pDevice12.Get(),
		&ComputeQueueDesc,
		IID_PPV_ARGS(m_cpComputeQueue.ReleaseAndGetAddressOf()));

	CreateFance(m_pComputeFence); // グラフィックス⇔コンピュート間の同期フェンス.
}

// スワップチェーンの作成.
void DirectX12::CreateSwapChain(MyComPtr<IDXGISwapChain4>& SwapChain)
{
	const bool waitable_compare = IsPresentWaitableCompareEnabled();
	// 待機オブジェクトを有効にするとフレームレイテンシ上限が効くため、SyncInterval=1のときだけ比較する.
	if (waitable_compare && GetPresentSyncIntervalForCompare() != 1)
	{
		throw std::invalid_argument("SENZAN_PRESENT_WAITABLE_COMPARE requires SENZAN_PRESENT_SYNC_COMPARE=1 or unset.");
	}

	// スワップ チェーン構造体の設定.
	DXGI_SWAP_CHAIN_DESC1 SwapChainDesc = {};
	SwapChainDesc.Width = WND_W;									//  画面の幅.
	SwapChainDesc.Height = WND_H;									//  画面の高さ.
	SwapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;				//  表示形式.
	SwapChainDesc.Stereo = false;									//  全画面モードかどうか.
	SwapChainDesc.SampleDesc.Count = 1;								//  ピクセル当たりのマルチサンプルの数.
	SwapChainDesc.SampleDesc.Quality = 0;							//  品質レベル(0~1).
	SwapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_SHADER_INPUT; // 合成結果をシェーダーから読む.
	SwapChainDesc.BufferCount = FrameBufferCount;					//  ﾊﾞｯｸﾊﾞｯﾌｧの数(コマンドアロケータの数と合わせる).
	SwapChainDesc.Scaling = DXGI_SCALING_STRETCH;					//  ﾊﾞｯｸﾊﾞｯﾌｧのｻｲｽﾞがﾀｰｹﾞｯﾄと等しくない場合のｻｲｽﾞ変更の動作.
	SwapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;		//  ﾌﾘｯﾌﾟ後は素早く破棄.
	SwapChainDesc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;			//  ｽﾜｯﾌﾟﾁｪｰﾝ,ﾊﾞｯｸﾊﾞｯﾌｧの透過性の動作
	SwapChainDesc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;	//  ｽﾜｯﾌﾟﾁｪｰﾝ動作のｵﾌﾟｼｮﾝ(ｳｨﾝﾄﾞｳﾌﾙｽｸ切り替え可能ﾓｰﾄﾞ).
	if (waitable_compare)
	{
		SwapChainDesc.Flags |= DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
	}

	MyAssert::IsFailed(
		_T("スワップチェーンの作成"),
		&IDXGIFactory2::CreateSwapChainForHwnd, m_pDxgiFactory.Get(),
		m_pCmdQueue.Get(),								// コマンドキュー.
		m_hWnd,											// ウィンドウハンドル.
		&SwapChainDesc,									// スワップチェーン設定.
		nullptr,										// ひとまずnullotrでよい.TODO : なにこれ
		nullptr,										// これもnulltrでよう
		(IDXGISwapChain1**)SwapChain.ReleaseAndGetAddressOf());	// (Out)スワップチェーン.

	MyAssert::IsFailed(
		_T("スワップチェーンディスクリプションの取得"),
		&IDXGISwapChain1::GetDesc1, SwapChain.Get(),
		&m_SwapChainDesc); // m_SwapChainDesc に格納

	if (waitable_compare)
	{
		// 作成時のインターフェースがv4とは限らないため、待機オブジェクト用に別途取り直す.
		MyComPtr<IDXGISwapChain2> swap_chain2;
		const HRESULT query_hr = SwapChain->QueryInterface(IID_PPV_ARGS(swap_chain2.ReleaseAndGetAddressOf()));
		if (FAILED(query_hr))
		{
			char message[256] = {};
			sprintf_s(message, "Present waitable compare: IDXGISwapChain2 query failed. HRESULT=0x%08lX\n", static_cast<unsigned long>(query_hr));
			throw std::runtime_error(message);
		}

		const HRESULT latency_hr = swap_chain2->SetMaximumFrameLatency(1);
		if (FAILED(latency_hr))
		{
			char message[256] = {};
			sprintf_s(message, "Present waitable compare: SetMaximumFrameLatency(1) failed. HRESULT=0x%08lX\n", static_cast<unsigned long>(latency_hr));
			throw std::runtime_error(message);
		}

		// ハンドルは1度だけ受け取り、nullなら有効化に失敗したものとして扱う.
		if (m_hFrameLatencyWaitable == nullptr)
		{
			m_hFrameLatencyWaitable = swap_chain2->GetFrameLatencyWaitableObject();
			if (m_hFrameLatencyWaitable == nullptr)
			{
				throw std::runtime_error("Present waitable compare: GetFrameLatencyWaitableObject returned null.");
			}
		}
	}
}

// レンダーターゲットの作成.
void DirectX12::CreateRenderTarget(
	MyComPtr<ID3D12DescriptorHeap>&			RenderTargetViewHeap,
	std::vector<MyComPtr<ID3D12Resource>>&	BackBuffer)
{
	// ディスクリプタヒープ構造体の作成.
	D3D12_DESCRIPTOR_HEAP_DESC HeapDesc = {};
	HeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;		// RTV用ヒープ.
	HeapDesc.NumDescriptors = 2;						// 2つのディスクリプタ.
	HeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;	// ヒープのオプション(特になしを設定).
	HeapDesc.NodeMask = 0;								// 単一アダプタ.					

	if (!RenderTargetViewHeap)
	{
		MyAssert::IsFailed(
			_T("ディスクリプタヒープの作成"),
			&ID3D12Device::CreateDescriptorHeap, m_pDevice12.Get(),
			&HeapDesc,
			IID_PPV_ARGS(RenderTargetViewHeap.ReleaseAndGetAddressOf()));
	}

	// スワップチェーン構造体.
	DXGI_SWAP_CHAIN_DESC SwcDesc = {};
	MyAssert::IsFailed(
		_T("スワップチェーン構造体を取得."),
		&IDXGISwapChain4::GetDesc, m_pSwapChain.Get(),
		&SwcDesc);

	// ﾃﾞｨｽｸﾘﾌﾟﾀﾋｰﾌﾟの先頭アドレスを取り出す.
	D3D12_CPU_DESCRIPTOR_HANDLE DescriptorHandle = RenderTargetViewHeap->GetCPUDescriptorHandleForHeapStart();

	// バックバッファをヒープの数分宣言.
	BackBuffer.resize(SwcDesc.BufferCount);

	// 描画パイプラインとビューの形式を揃える.
	D3D12_RENDER_TARGET_VIEW_DESC RTVDesc = {};
	RTVDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	RTVDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;

	// バックバファの数分.
	for (UINT i = 0; i < (SwcDesc.BufferCount); ++i)
	{
		MyAssert::IsFailed(
			_T("スワップチェーン内のバッファーとビューを関連づける"),
			&IDXGISwapChain4::GetBuffer, m_pSwapChain.Get(),
			i,
			IID_PPV_ARGS(BackBuffer[i].GetAddressOf()));

		RTVDesc.Format = BackBuffer[i]->GetDesc().Format;

		// レンダーターゲットビューを生成する.
		m_pDevice12->CreateRenderTargetView(
			BackBuffer[i].Get(),
			&RTVDesc,
			DescriptorHandle);

		// ポインタをずらす.
		DescriptorHandle.ptr += m_pDevice12->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	}

	DXGI_SWAP_CHAIN_DESC1 Desc = {};
	MyAssert::IsFailed(
		_T("画面幅を取得"),
		&IDXGISwapChain4::GetDesc1, m_pSwapChain.Get(),
		&Desc);

	m_pViewport.reset(new CD3DX12_VIEWPORT(BackBuffer[0].Get()));
	m_pScissorRect.reset(new CD3DX12_RECT(0, 0, Desc.Width, Desc.Height));

}

// 深度バッファ作成.
void DirectX12::CreateDepthDesc(
	MyComPtr<ID3D12Resource>&		DepthBuffer,
	MyComPtr<ID3D12DescriptorHeap>&	DepthHeap,
	MyComPtr<ID3D12DescriptorHeap>& DepthSRVHeap)
{
	DXGI_SWAP_CHAIN_DESC1 desc = {};
	MyAssert::IsFailed(
		_T("スワップチェーンの取り出し"),
		&IDXGISwapChain4::GetDesc1, m_pSwapChain.Get(),
		&desc);

	// 深度バッファの仕様.
	D3D12_RESOURCE_DESC DepthResourceDesc = 
		CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R32_TYPELESS, 
		desc.Width, desc.Height);
	DepthResourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

	// デプス用ヒーププロパティ.
	D3D12_HEAP_PROPERTIES DepthHeapProperty = {};
	DepthHeapProperty.Type = D3D12_HEAP_TYPE_DEFAULT;					// DEFAULTだから後はUNKNOWNでよし.
	DepthHeapProperty.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
	DepthHeapProperty.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;

	// このクリアバリューが重要な意味を持つ.
	m_DepthClearValue.DepthStencil.Depth = 1.0f;		// 深さ１(最大値)でクリア.
	m_DepthClearValue.Format = DXGI_FORMAT_D32_FLOAT;	// 32bit深度値としてクリア.

	MyAssert::IsFailed(
		_T("深度バッファリソースを作成"),
		&ID3D12Device::CreateCommittedResource, m_pDevice12.Get(),
		&DepthHeapProperty,							// ヒーププロパティの設定.
		D3D12_HEAP_FLAG_NONE,						// ヒープのオプション(特になしを設定).
		&DepthResourceDesc,							// リソースの仕様.
		D3D12_RESOURCE_STATE_DEPTH_WRITE,			// リソースの初期状態.
		&m_DepthClearValue,							// 深度バッファをクリアするための設定.
		IID_PPV_ARGS(DepthBuffer.ReleaseAndGetAddressOf())); // (Out)深度バッファ.

	// 深度ステンシルビュー用のデスクリプタヒープを作成
	D3D12_DESCRIPTOR_HEAP_DESC DsvHeapDesc = {};
	DsvHeapDesc.NumDescriptors = 1;                   // 深度ビュー1つ.
	DsvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;// デスクリプタヒープのタイプ.
	DsvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

	MyAssert::IsFailed(
		_T("深度ステンシルビュー用のデスクリプタヒープを作成"),
		&ID3D12Device::CreateDescriptorHeap, m_pDevice12.Get(),
		&DsvHeapDesc,										// ヒープの設定.
		IID_PPV_ARGS(DepthHeap.ReleaseAndGetAddressOf()));	// (Out)デスクリプタヒープ.
	
	// 深度ビュー作成.
	D3D12_DEPTH_STENCIL_VIEW_DESC DsvDesc = {};
	DsvDesc.Format = DXGI_FORMAT_D32_FLOAT;					// デプスフォーマット.
	DsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;	// 2Dテクスチャ.
	DsvDesc.Flags = D3D12_DSV_FLAG_NONE;					// フラグなし.

	D3D12_CPU_DESCRIPTOR_HANDLE handle = DepthHeap->GetCPUDescriptorHandleForHeapStart();

	m_pDevice12->CreateDepthStencilView(
		m_pDepthBuffer.Get(),								// 深度バッファ.
		&DsvDesc,											// 深度ビューの設定.
		DepthHeap->GetCPUDescriptorHandleForHeapStart());	// ヒープ内の位置.

	D3D12_DESCRIPTOR_HEAP_DESC HeapDesc = {};
	HeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	HeapDesc.NodeMask = 0;
	HeapDesc.NumDescriptors = 1;
	HeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;

	MyAssert::IsFailed(
		_T("SRVのディスクリプタヒープを作成"),
		&ID3D12Device::CreateDescriptorHeap, m_pDevice12,
		&HeapDesc, IID_PPV_ARGS(DepthSRVHeap.ReleaseAndGetAddressOf()));
	
	D3D12_SHADER_RESOURCE_VIEW_DESC DepthSrvResDesc = {};
	DepthSrvResDesc.Format = DXGI_FORMAT_R32_FLOAT;
	DepthSrvResDesc.Texture2D.MipLevels = 1;
	DepthSrvResDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	DepthSrvResDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;

	auto srvHandle = DepthSRVHeap->GetCPUDescriptorHandleForHeapStart();
	m_pDevice12->CreateShaderResourceView(DepthBuffer.Get(), &DepthSrvResDesc, srvHandle);

}

// シーンビューの作成.
void DirectX12::CreateSceneDesc()
{
	// ---- リソース作成 ----
	auto heapProp = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
	// sizeof(SceneData) を256バイトの倍数に切り上げ
	auto resDesc = CD3DX12_RESOURCE_DESC::Buffer((sizeof(SceneData) + 0xff) & ~0xff);

	DirectX::XMFLOAT3 eye_pos(0, 0, -50);
	DirectX::XMFLOAT3 target_pos(0, 0, 0);
	DirectX::XMFLOAT3 up_vec(0, 1, 0);
	const DirectX::XMMATRIX initial_view =
		DirectX::XMMatrixLookAtLH(
		DirectX::XMLoadFloat3(&eye_pos),
		DirectX::XMLoadFloat3(&target_pos),
		DirectX::XMLoadFloat3(&up_vec));

	// アスペクト比はレンダリングループ内で更新するか、Dx12::Initialize()で一度設定
	// ここでは、既に m_pSwapChain が初期化されていると仮定し、その幅と高さを使用
	float aspectRatio = static_cast<float>(m_SwapChainDesc.Width) / static_cast<float>(m_SwapChainDesc.Height);
	const DirectX::XMMATRIX initial_proj =
		DirectX::XMMatrixPerspectiveFovLH
		(DirectX::XM_PIDIV4, // 画角は45°
		aspectRatio,         // アス比
		0.1f,                // 近い方
		1000.0f              // 遠い方
		);

	// FrameBufferCount分スロットを作る(CPUが次フレーム分をUpdateSceneBuffer()で書き込む間、
	// GPUが前フレーム分を読み終えていない、という競合を単一バッファでは防げないため).
	for (UINT i = 0; i < FrameBufferCount; ++i)
	{
		MyAssert::IsFailed(
			_T("定数バッファ作成 (Scene)"),
			&ID3D12Device::CreateCommittedResource, m_pDevice12.Get(), // クラスメンバーのデバイスを使用
			&heapProp,
			D3D12_HEAP_FLAG_NONE,
			&resDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ,
			nullptr,
			IID_PPV_ARGS(m_pSceneConstBuff[i].ReleaseAndGetAddressOf()));

		// ---- バッファをマップ ----
		MyAssert::IsFailed(
			_T("シーン情報のマップ"),
			&ID3D12Resource::Map, m_pSceneConstBuff[i].Get(),
			0, nullptr,
			reinterpret_cast<void**>(&m_pMappedSceneData[i]));

		// ---- 初期値設定 ----
		if (m_pMappedSceneData[i]) {
			m_pMappedSceneData[i]->view = initial_view;
			m_pMappedSceneData[i]->proj = initial_proj;
			m_pMappedSceneData[i]->eye  = eye_pos;
		}
		else {
			std::cerr << "Error: m_pMappedSceneData[" << i << "] is null after mapping Scene Constant Buffer." << std::endl;
		}

		// 2系統目も同型で用意する(初回UpdateEditorSceneBuffer()までの間、変な絵にならないよう同じ初期値を入れる).
		MyAssert::IsFailed(
			_T("定数バッファ作成 (EditorScene)"),
			&ID3D12Device::CreateCommittedResource, m_pDevice12.Get(),
			&heapProp,
			D3D12_HEAP_FLAG_NONE,
			&resDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ,
			nullptr,
			IID_PPV_ARGS(m_pEditorSceneConstBuff[i].ReleaseAndGetAddressOf()));

		MyAssert::IsFailed(
			_T("エディターシーン情報のマップ"),
			&ID3D12Resource::Map, m_pEditorSceneConstBuff[i].Get(),
			0, nullptr,
			reinterpret_cast<void**>(&m_pEditorMappedSceneData[i]));

		if (m_pEditorMappedSceneData[i]) {
			m_pEditorMappedSceneData[i]->view = initial_view;
			m_pEditorMappedSceneData[i]->proj = initial_proj;
			m_pEditorMappedSceneData[i]->eye  = eye_pos;
		}
		else {
			std::cerr << "Error: m_pEditorMappedSceneData[" << i << "] is null after mapping Editor Scene Constant Buffer." << std::endl;
		}
	}
}

// フェンスの作成.
void DirectX12::CreateFance(MyComPtr<ID3D12Fence>& Fence)
{
	MyAssert::IsFailed(
		_T("フェンスの生成"),
		&ID3D12Device::CreateFence, m_pDevice12.Get(),
		m_FenceValue,									// 初期化子.
		D3D12_FENCE_FLAG_NONE,							// フェンスのオプション.
		IID_PPV_ARGS(Fence.ReleaseAndGetAddressOf()));// (Out) フェンス.
}

// テクスチャロードテーブルの作成.
void DirectX12::CreateTextureLoadTable()
{
	m_LoadLambdaTable["sph"] =
		m_LoadLambdaTable["spa"] =
		m_LoadLambdaTable["bmp"] =
		m_LoadLambdaTable["png"] =
		m_LoadLambdaTable["jpg"] =
		[](const std::wstring& path, DirectX::TexMetadata* meta, DirectX::ScratchImage& img)->HRESULT {
		return LoadFromWICFile(path.c_str(), DirectX::WIC_FLAGS_NONE, meta, img);
		};

	m_LoadLambdaTable["tga"] = [](const std::wstring& path, DirectX::TexMetadata* meta, DirectX::ScratchImage& img)->HRESULT {
		return LoadFromTGAFile(path.c_str(), meta, img);
		};

	m_LoadLambdaTable["dds"] = [](const std::wstring& path, DirectX::TexMetadata* meta, DirectX::ScratchImage& img)->HRESULT {
		return LoadFromDDSFile(path.c_str(), DirectX::DDS_FLAGS_NONE, meta, img);
		};

}

// CPUデータをDestResourceへ同期的にアップロードする(一時コマンドリスト+フェンス待機).
void DirectX12::UploadBufferSync(ID3D12Resource* DestResource, const void* SrcData, UINT64 Size, D3D12_RESOURCE_STATES StateAfter)
{
	if (DestResource == nullptr || SrcData == nullptr || Size == 0) { return; }

	// --- 中間アップロードリソースを作成し、CPUデータをコピーする ---
	MyComPtr<ID3D12Resource> upload_buffer;
	const auto upload_heap_prop = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
	const auto upload_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(Size);
	MyAssert::IsFailed(_T("UploadBufferSync: アップロードバッファの作成"),
		&ID3D12Device::CreateCommittedResource, m_pDevice12.Get(),
		&upload_heap_prop, D3D12_HEAP_FLAG_NONE, &upload_buffer_desc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
		IID_PPV_ARGS(upload_buffer.ReleaseAndGetAddressOf()));

	void* p_mapped = nullptr;
	MyAssert::IsFailed(_T("UploadBufferSync: アップロードバッファをマップ"),
		&ID3D12Resource::Map, upload_buffer.Get(), 0, nullptr, &p_mapped);
	std::memcpy(p_mapped, SrcData, static_cast<size_t>(Size));
	upload_buffer->Unmap(0, nullptr);

	// --- ロード専用の一時コマンドリストでコピー+バリアを記録する ---
	// (毎フレームの共有コマンドリストm_pCmdListとは独立させる. フレーム描画中に呼ばれても
	// そちらの記録状態へ影響しないようにするため).
	MyComPtr<ID3D12CommandAllocator> temp_allocator;
	MyComPtr<ID3D12GraphicsCommandList> temp_cmd_list;
	MyAssert::IsFailed(_T("UploadBufferSync: 一時コマンドアロケータの生成"),
		&ID3D12Device::CreateCommandAllocator, m_pDevice12.Get(),
		D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(temp_allocator.ReleaseAndGetAddressOf()));
	MyAssert::IsFailed(_T("UploadBufferSync: 一時コマンドリストの生成"),
		&ID3D12Device::CreateCommandList, m_pDevice12.Get(),
		0, D3D12_COMMAND_LIST_TYPE_DIRECT, temp_allocator.Get(), nullptr,
		IID_PPV_ARGS(temp_cmd_list.ReleaseAndGetAddressOf()));

	temp_cmd_list->CopyBufferRegion(DestResource, 0, upload_buffer.Get(), 0, Size);

	const CD3DX12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(
		DestResource, D3D12_RESOURCE_STATE_COPY_DEST, StateAfter);
	temp_cmd_list->ResourceBarrier(1, &barrier);

	MyAssert::IsFailed(_T("アップロード用コマンドリストを閉じる"),
		&ID3D12GraphicsCommandList::Close, temp_cmd_list.Get());

	// 送信前に待機手段を用意し、完了まで中間バッファを保持する.
	const UploadCompletion completion{ *m_pDevice12.Get() };
	completion.Submit(*m_pCmdQueue.Get(), *temp_cmd_list.Get());
	WaitFenceOrTerminateOnDeviceLoss(completion.GetFence(), completion.GetEvent(), UploadCompletion::TARGET_VALUE);
}

// UploadBufferSync()の複数件まとめ版(詳細はヘッダのコメント参照). 中間アップロードバッファは
// 件数ぶんまとめて作成し、1本の一時コマンドリストへ全件のコピー+バリアを記録してから
// 1回だけ実行・フェンス待機する.
void DirectX12::UploadBuffersSync(const std::vector<DX12BufferUploadRequest>& Requests)
{
	if (Requests.empty()) { return; }

	const auto upload_heap_prop = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);

	MyComPtr<ID3D12CommandAllocator> temp_allocator;
	MyComPtr<ID3D12GraphicsCommandList> temp_cmd_list;
	MyAssert::IsFailed(_T("UploadBuffersSync: 一時コマンドアロケータの生成"),
		&ID3D12Device::CreateCommandAllocator, m_pDevice12.Get(),
		D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(temp_allocator.ReleaseAndGetAddressOf()));
	MyAssert::IsFailed(_T("UploadBuffersSync: 一時コマンドリストの生成"),
		&ID3D12Device::CreateCommandList, m_pDevice12.Get(),
		0, D3D12_COMMAND_LIST_TYPE_DIRECT, temp_allocator.Get(), nullptr,
		IID_PPV_ARGS(temp_cmd_list.ReleaseAndGetAddressOf()));

	// 中間アップロードリソースは全件ぶん生きたまま保持する(この関数を抜けるまでGPUが参照するため).
	std::vector<MyComPtr<ID3D12Resource>> upload_buffers;
	upload_buffers.reserve(Requests.size());

	for (const DX12BufferUploadRequest& request : Requests)
	{
		if (request.DestResource == nullptr || request.SrcData == nullptr || request.Size == 0) { continue; }

		MyComPtr<ID3D12Resource> upload_buffer;
		const auto upload_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(request.Size);
		MyAssert::IsFailed(_T("UploadBuffersSync: アップロードバッファの作成"),
			&ID3D12Device::CreateCommittedResource, m_pDevice12.Get(),
			&upload_heap_prop, D3D12_HEAP_FLAG_NONE, &upload_buffer_desc,
			D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
			IID_PPV_ARGS(upload_buffer.ReleaseAndGetAddressOf()));

		void* p_mapped = nullptr;
		MyAssert::IsFailed(_T("UploadBuffersSync: アップロードバッファをマップ"),
			&ID3D12Resource::Map, upload_buffer.Get(), 0, nullptr, &p_mapped);
		std::memcpy(p_mapped, request.SrcData, static_cast<size_t>(request.Size));
		upload_buffer->Unmap(0, nullptr);

		temp_cmd_list->CopyBufferRegion(request.DestResource, 0, upload_buffer.Get(), 0, request.Size);

		const CD3DX12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(
			request.DestResource, D3D12_RESOURCE_STATE_COPY_DEST, request.StateAfter);
		temp_cmd_list->ResourceBarrier(1, &barrier);

		upload_buffers.push_back(std::move(upload_buffer));
	}

	MyAssert::IsFailed(_T("アップロード用コマンドリストを閉じる"),
		&ID3D12GraphicsCommandList::Close, temp_cmd_list.Get());

	// 送信前に待機手段を用意し、完了まで中間バッファを保持する.
	const UploadCompletion completion{ *m_pDevice12.Get() };
	completion.Submit(*m_pCmdQueue.Get(), *temp_cmd_list.Get());
	WaitFenceOrTerminateOnDeviceLoss(completion.GetFence(), completion.GetEvent(), UploadCompletion::TARGET_VALUE);
}

// テクスチャ名からテクスチャバッファ作成、中身をコピーする.
MyComPtr<ID3D12Resource> DirectX12::CreateTextureFromFile(const char* Texpath, const CpuTextureData* Prepared)
{
#if _DEBUG
	// 無効時は時刻も取らない.
	char trace_path[1024] = {};
	const DWORD trace_path_length = GetEnvironmentVariableA("SENZAN_TEXTURE_LOAD_TRACE", trace_path, sizeof(trace_path));
	const bool trace_enabled = trace_path_length > 0 && trace_path_length < sizeof(trace_path);
	std::chrono::steady_clock::time_point trace_begin{};
	std::chrono::steady_clock::time_point trace_decode_end{};
	std::chrono::steady_clock::time_point trace_default_alloc_end{};
	std::chrono::steady_clock::time_point trace_footprints_end{};
	std::chrono::steady_clock::time_point trace_upload_alloc_end{};
	std::chrono::steady_clock::time_point trace_command_setup_end{};
	std::chrono::steady_clock::time_point trace_update_subresources_end{};
	std::chrono::steady_clock::time_point trace_prepare_end{};
	std::chrono::steady_clock::time_point trace_submit_end{};
	std::chrono::steady_clock::time_point trace_wait_end{};
	std::chrono::steady_clock::time_point trace_finalize_end{};
	if (trace_enabled) {
		trace_begin = std::chrono::steady_clock::now();
	}
#endif

	// 先読み画像は所有者を残したまま、転送完了まで参照する.
	const DirectX::TexMetadata* p_metadata = nullptr;
	const DirectX::ScratchImage* p_image = nullptr;
	DirectX::TexMetadata decoded_metadata = {};
	DirectX::ScratchImage decoded_image = {};

#if _DEBUG
	// 既定OFF、明示時のみ照合する.
	unsigned long long cooked_cache_hit = 0;
#endif
	HRESULT Result = E_FAIL;

	if (Prepared != nullptr)
	{
		p_metadata = &Prepared->GetMetadata();
		p_image = &Prepared->GetImage();
	}
	else
	{
		const std::string TexPath = Texpath;
		const std::wstring wTexPath = MyString::StringToWString(TexPath);
		const std::string Extension = MyFilePath::GetExtension(TexPath);

#if _DEBUG
		// 保存先の絶対パス判定はキャッシュ側で行う.
		char compare_flag[8]{};
		const DWORD flag_len = GetEnvironmentVariableA("SENZAN_TEXTURE_COOK_COMPARE", compare_flag, sizeof(compare_flag));
		if (flag_len == 1 && compare_flag[0] == '1') {
			wchar_t cooked_dir[1024]{};
			const DWORD dir_len = GetEnvironmentVariableW(L"SENZAN_TEXTURE_COOK_DIR", cooked_dir, _countof(cooked_dir));
			if (dir_len > 0 && dir_len < _countof(cooked_dir) &&
				CookedTextureCache::TryLoad(wTexPath.c_str(), cooked_dir, decoded_metadata, decoded_image)) {
				Result = S_OK;
				cooked_cache_hit = 1;
			}
		}
#endif
		if (FAILED(Result)) {
			Result = m_LoadLambdaTable[Extension](wTexPath, &decoded_metadata, decoded_image);
		}

		if (FAILED(Result)) {
			// テクスチャ1枚の欠損でアプリ全体をブロックしないよう、モーダル表示はせず
			// ログのみに留める(呼び出し側がnullptrを見てデフォルトテクスチャへフォールバックする).
			std::string_view ErrorMessage = MyAssert::HResultToJapanese(Result);
			std::cerr << "Texture Load Error(" << TexPath << "): " << ErrorMessage << std::endl;
			return MyComPtr<ID3D12Resource>();
		}
		p_metadata = &decoded_metadata;
		p_image = &decoded_image;
	}

#if _DEBUG
	if (trace_enabled) {
		trace_decode_end = std::chrono::steady_clock::now();
	}
#endif
	// --- 1. GPUがシェーダーから読み取るためのデフォルトヒープ上のテクスチャリソースを作成 ---
	D3D12_RESOURCE_DESC TexResDesc = CD3DX12_RESOURCE_DESC::Tex2D(
		p_metadata->format,
		p_metadata->width,
		static_cast<UINT>(p_metadata->height),
		static_cast<UINT16>(p_metadata->arraySize),
		static_cast<UINT16>(p_metadata->mipLevels)
	);

	MyComPtr<ID3D12Resource> textureResource = {};
	CD3DX12_HEAP_PROPERTIES heapPropsDefault(D3D12_HEAP_TYPE_DEFAULT);

	Result = m_pDevice12->CreateCommittedResource(
		&heapPropsDefault,
		D3D12_HEAP_FLAG_NONE,
		&TexResDesc,
		D3D12_RESOURCE_STATE_COPY_DEST, // 初期状態はコピー先
		nullptr,
		IID_PPV_ARGS(textureResource.ReleaseAndGetAddressOf())
	);
	if (FAILED(Result)) {
		return MyComPtr<ID3D12Resource>();
	}

	// --- 2. CPUからGPUへのデータ転送用の中間アップロードリソースを作成 ---
#if _DEBUG
	if (trace_enabled) { trace_default_alloc_end = std::chrono::steady_clock::now(); }
#endif
	UINT64 uploadBufferSize = 0;
	std::vector<D3D12_SUBRESOURCE_DATA> subresources;

	for (size_t arraySlice = 0; arraySlice < p_metadata->arraySize; ++arraySlice)
	{
		for (size_t mipLevel = 0; mipLevel < p_metadata->mipLevels; ++mipLevel)
		{
			const DirectX::Image* img = p_image->GetImage(mipLevel, arraySlice, 0);
			if (!img) {
				return MyComPtr<ID3D12Resource>();
			}

			D3D12_SUBRESOURCE_DATA sd;
			sd.pData = img->pixels;
			sd.RowPitch = img->rowPitch;
			sd.SlicePitch = img->slicePitch;
			subresources.push_back(sd);
		}
	}

	m_pDevice12->GetCopyableFootprints(
		&TexResDesc,
		0,
		static_cast<UINT>(subresources.size()),
		0,
		nullptr,
		nullptr,
		nullptr,
		&uploadBufferSize
	);

#if _DEBUG
	if (trace_enabled) { trace_footprints_end = std::chrono::steady_clock::now(); }
#endif
	MyComPtr<ID3D12Resource> textureUploadHeap = {}; // ローカル変数として MyComPtr を宣言

	CD3DX12_HEAP_PROPERTIES heapPropsUpload(D3D12_HEAP_TYPE_UPLOAD);
	D3D12_RESOURCE_DESC bufferResDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadBufferSize);

	Result = m_pDevice12->CreateCommittedResource(
		&heapPropsUpload,
		D3D12_HEAP_FLAG_NONE,
		&bufferResDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(textureUploadHeap.ReleaseAndGetAddressOf())
	);
	if (FAILED(Result)) {
		return MyComPtr<ID3D12Resource>();
	}

	// --- 3. コマンドリストにコピーとバリアコマンドを追加 ---
#if _DEBUG
	if (trace_enabled) { trace_upload_alloc_end = std::chrono::steady_clock::now(); }
#endif
	// テクスチャロード専用の一時コマンドリストとアロケータを使用する
	MyComPtr<ID3D12CommandAllocator> tempCmdAllocator;
	MyComPtr<ID3D12GraphicsCommandList> tempCmdList;

	MyAssert::IsFailed(
		_T("一時コマンドアロケータの生成"),
		&ID3D12Device::CreateCommandAllocator, m_pDevice12.Get(),
		D3D12_COMMAND_LIST_TYPE_DIRECT,
		IID_PPV_ARGS(tempCmdAllocator.ReleaseAndGetAddressOf()));

	MyAssert::IsFailed(
		_T("一時コマンドリストの生成"),
		&ID3D12Device::CreateCommandList, m_pDevice12.Get(),
		0,
		D3D12_COMMAND_LIST_TYPE_DIRECT,
		tempCmdAllocator.Get(),
		nullptr,
		IID_PPV_ARGS(tempCmdList.ReleaseAndGetAddressOf()));

	// UpdateSubresources は CopyCommandList を引数に取る
#if _DEBUG
	if (trace_enabled) { trace_command_setup_end = std::chrono::steady_clock::now(); }
#endif
	UpdateSubresources(
		tempCmdList.Get(), // tempCmdList を使用
		textureResource.Get(),
		textureUploadHeap.Get(),
		0,
		0,
		static_cast<UINT>(subresources.size()),
		subresources.data()
	);

	// テクスチャリソースをシェーダーリソース状態に遷移
#if _DEBUG
	if (trace_enabled) { trace_update_subresources_end = std::chrono::steady_clock::now(); }
#endif
	CD3DX12_RESOURCE_BARRIER textureBarrier = CD3DX12_RESOURCE_BARRIER::Transition(
		textureResource.Get(),
		D3D12_RESOURCE_STATE_COPY_DEST,
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
	);
	tempCmdList->ResourceBarrier(1, &textureBarrier);

	MyAssert::IsFailed(_T("アップロード用コマンドリストを閉じる"),
		&ID3D12GraphicsCommandList::Close, tempCmdList.Get());

#if _DEBUG
	if (trace_enabled) {
		trace_prepare_end = std::chrono::steady_clock::now();
	}
#endif

	{
		// 送信前に待機手段を用意し、完了までテクスチャの転送資源を保持する.
		const UploadCompletion completion{ *m_pDevice12.Get() };
		completion.Submit(*m_pCmdQueue.Get(), *tempCmdList.Get());

#if _DEBUG
		if (trace_enabled) {
			trace_submit_end = std::chrono::steady_clock::now();
		}
#endif
		// イベントがシグナルされるまで待つ(INFINITEはGPUデバイスロスト時に無応答のまま
		// 永久ハングするため使わない. BeginDraw/WaitForGPUと同じ理由).
		WaitFenceOrTerminateOnDeviceLoss(completion.GetFence(), completion.GetEvent(), UploadCompletion::TARGET_VALUE);
#if _DEBUG
		if (trace_enabled) {
			trace_wait_end = std::chrono::steady_clock::now();
		}
#endif
	}

#if _DEBUG
	if (trace_enabled) {
		trace_finalize_end = std::chrono::steady_clock::now();
		auto to_ms = [](std::chrono::steady_clock::duration d) -> double {
			double ms = std::chrono::duration<double, std::milli>(d).count();
			if (ms < 0.0 || !std::isfinite(ms)) {
				ms = 0.0;
			}
			return ms;
		};
		double decode_ms = to_ms(trace_decode_end - trace_begin);
		double prepare_ms = to_ms(trace_prepare_end - trace_decode_end);
		double submit_ms = to_ms(trace_submit_end - trace_prepare_end);
		double wait_ms = to_ms(trace_wait_end - trace_submit_end);
		double finalize_ms = to_ms(trace_finalize_end - trace_wait_end);
		double total_ms = to_ms(trace_finalize_end - trace_begin);
		unsigned long long load_index = s_TextureLoadIndex.fetch_add(1, std::memory_order_relaxed);
		AppendTextureLoadTrace(trace_path, load_index, total_ms, decode_ms, prepare_ms, submit_ms, wait_ms, finalize_ms,
			static_cast<unsigned long long>(p_metadata->width),
			static_cast<unsigned long long>(p_metadata->height),
			static_cast<unsigned long long>(p_metadata->arraySize),
			static_cast<unsigned long long>(p_metadata->mipLevels),
			static_cast<unsigned long long>(p_image->GetPixelsSize()),
			static_cast<unsigned long long>(uploadBufferSize),
			cooked_cache_hit,
			to_ms(trace_default_alloc_end - trace_decode_end),
			to_ms(trace_footprints_end - trace_default_alloc_end),
			to_ms(trace_upload_alloc_end - trace_footprints_end),
			to_ms(trace_command_setup_end - trace_upload_alloc_end),
			to_ms(trace_update_subresources_end - trace_command_setup_end),
			to_ms(trace_prepare_end - trace_update_subresources_end));
	}
#endif
	return textureResource;
}

// アダプターを見つける.
IDXGIAdapter* DirectX12::FindAdapter(std::wstring FindWord)
{
	// アタブター(見つけたグラボを入れる).
	std::vector <IDXGIAdapter*> Adapter;

	// ここに特定の名前を持つアダプターが入る.
	IDXGIAdapter* TmpAdapter = nullptr;

	// forですべてのアダプターをベクター配列に入れる.
	for (int i = 0; m_pDxgiFactory->EnumAdapters(i, &TmpAdapter) != DXGI_ERROR_NOT_FOUND; ++i) {
		Adapter.push_back(TmpAdapter);
	}

	// 取り出したアダプターから情報を持ってくる.
	for (auto Adpt : Adapter) {

		DXGI_ADAPTER_DESC Adesc = {};

		// アダプター情報を取り出す.
		Adpt->GetDesc(&Adesc);

		// 名前を取り出す.
		std::wstring strDesc = Adesc.Description;

		// NVIDIAなら格納.
		if (strDesc.find(FindWord) != std::string::npos) {
			return Adpt;
		}
	}

	return nullptr;
}

// デバッグモードを起動.
void DirectX12::EnableDebuglayer()
{
	ID3D12Debug* DebugLayer = nullptr;
	
	// デバッグレイヤーインターフェースを取得.
	D3D12GetDebugInterface(IID_PPV_ARGS(&DebugLayer));

	// デバッグレイヤーを有効.
	DebugLayer->EnableDebugLayer();	

	// 解放.
	DebugLayer->Release();
}
