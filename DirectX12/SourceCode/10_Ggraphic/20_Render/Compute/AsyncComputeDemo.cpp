#include "stdafx.h"
#include "AsyncComputeDemo.h"


#include <d3dcompiler.h>

#include "10_Device/DirectX/DirectX12.h"
#include "99_Utility/ComPtr/ComPtr.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

#include "..\..\..\..\Data\Library\DirectXTex\Common\d3dx12.h"

#if _DEBUG
#include <cmath>
#include <cstdio>
#include <cstring>
#endif

namespace {

	constexpr UINT kElementCount    = 256;   // 検証するfloat要素数(64スレッドx4ディスパッチ).
	constexpr UINT kThreadsPerGroup = 64;
	constexpr UINT kDispatchGroups  = kElementCount / kThreadsPerGroup;
	constexpr UINT kIntervalFrames  = 180;  // 実行間隔(フレーム).

	const char* StateToText(bool InFlight)
	{
		return InFlight ? "in flight" : "idle";
	}

}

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
	static ComputeCpuTrace s_Trace(".compute.csv");
	return s_Trace;
}

} // namespace
#endif

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 非同期計算のリソースと実行状態を管理する.
**********************************************************************************/
class AsyncComputeDemo::Impl
{
public:
	Impl();
	~Impl();
	bool Initialize(ID3D12Device* pDevice);
	void Tick(DirectX12& Dx12);
	void Verify();

private:
	bool CreatePipeline(ID3D12Device* pDevice);
	bool CreateBuffersAndCommands(ID3D12Device* pDevice);
	void CreateTimestampResources(ID3D12Device* pDevice);
	bool Execute(DirectX12& Dx12);
#if _DEBUG
	unsigned long long TraceFrame() const noexcept { return static_cast<unsigned long long>(m_FrameCounter); }
#endif

private:
	MyComPtr<ID3D12RootSignature>       m_pRootSignature;
	MyComPtr<ID3D12PipelineState>       m_pPipelineState;
	MyComPtr<ID3D12CommandAllocator>    m_pAllocator;
	MyComPtr<ID3D12GraphicsCommandList> m_pCommandList;

	MyComPtr<ID3D12Resource> m_pOutputBuffer;   // コンピュート書き込み先(UAV).
	MyComPtr<ID3D12Resource> m_pReadbackBuffer; // 読み戻し用(READBACK).

	MyComPtr<ID3D12QueryHeap> m_pTimestampHeap;     // GPU所要時間計測用(開始/終了の2スロット).
	MyComPtr<ID3D12Resource>  m_pTimestampReadback; // 計測結果の読み戻し先(常時マップ).
	std::uint64_t* m_pMappedTimestamps; // 計測結果のアドレス(非所有).
	UINT64 m_TimestampFrequency;        // コンピュートキューのタイムスタンプ周波数.

	HANDLE m_FenceEvent; // フェンス待機用イベント.

	UINT   m_FrameCounter;      // 経過フレーム数.
	bool   m_InFlight;          // 計算実行中.
	UINT64 m_PendingFenceValue; // 完了待ちのフェンス値.
	int    m_RunCount;          // 実行回数.
};

// 初期化.
AsyncComputeDemo::Impl::Impl()
	: m_pRootSignature         {}
	, m_pPipelineState         {}
	, m_pAllocator             {}
	, m_pCommandList           {}
	, m_pOutputBuffer          {}
	, m_pReadbackBuffer        {}
	, m_pTimestampHeap         {}
	, m_pTimestampReadback     {}
	, m_pMappedTimestamps      { nullptr }
	, m_TimestampFrequency     { 0 }
	, m_FenceEvent             { nullptr }
	, m_FrameCounter           { 0 }
	, m_InFlight               { false }
	, m_PendingFenceValue      { 0 }
	, m_RunCount               { 0 }
{
}

// 同期イベントを解放する.
AsyncComputeDemo::Impl::~Impl()
{
	if (m_FenceEvent) { CloseHandle(m_FenceEvent); }
}

bool AsyncComputeDemo::Impl::Initialize(ID3D12Device* pDevice)
{
#if _DEBUG
	ComputeCpuTrace& trace = GetComputeCpuTrace();
	ComputeCpuTrace::Scope total{ trace, "initialize.total", TraceFrame() };
#endif
	bool pipeline_ok = false;
	{
#if _DEBUG
		ComputeCpuTrace::Scope stage{ trace, "create_pipeline", TraceFrame() };
#endif
		pipeline_ok = CreatePipeline(pDevice);
#if _DEBUG
		stage.SetResult(pipeline_ok ? 1 : 0);
#endif
	}
	if (!pipeline_ok) { return false; }
	bool buffers_ok = false;
	{
#if _DEBUG
		ComputeCpuTrace::Scope stage{ trace, "create_buffers", TraceFrame() };
#endif
		buffers_ok = CreateBuffersAndCommands(pDevice);
#if _DEBUG
		stage.SetResult(buffers_ok ? 1 : 0);
#endif
	}
	if (!buffers_ok) { return false; }

	// タイムスタンプ非対応環境ではGPU時間ログだけ省略する(致命ではない).
	{
#if _DEBUG
		ComputeCpuTrace::Scope stage{ trace, "create_timestamps", TraceFrame() };
#endif
		CreateTimestampResources(pDevice);
	}

	{
#if _DEBUG
		ComputeCpuTrace::Scope stage{ trace, "create_event", TraceFrame() };
#endif
		m_FenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
#if _DEBUG
		stage.SetResult(m_FenceEvent != nullptr ? 1 : 0);
#endif
	}
	return m_FenceEvent != nullptr;
}

// 空ルートシグネチャ(UAV1つ)+コンピュートPSOを作成する.
bool AsyncComputeDemo::Impl::CreatePipeline(ID3D12Device* pDevice)
{
	CD3DX12_ROOT_PARAMETER root_param{};
	root_param.InitAsUnorderedAccessView(0);

	D3D12_ROOT_SIGNATURE_DESC root_desc{};
	root_desc.NumParameters = 1;
	root_desc.pParameters   = &root_param;
	root_desc.Flags         = D3D12_ROOT_SIGNATURE_FLAG_NONE; // コンピュートはIA入力不要.

	MyComPtr<ID3DBlob> sig_blob(nullptr);
	if (FAILED(D3D12SerializeRootSignature(&root_desc, D3D_ROOT_SIGNATURE_VERSION_1, sig_blob.GetAddressOf(), nullptr)))
	{
		return false;
	}
	if (FAILED(pDevice->CreateRootSignature(0, sig_blob->GetBufferPointer(), sig_blob->GetBufferSize(), IID_PPV_ARGS(m_pRootSignature.ReleaseAndGetAddressOf()))))
	{
		return false;
	}

	MyComPtr<ID3DBlob> cs_blob(nullptr);
#if _DEBUG
	constexpr UINT kCompileFlags = D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
	ID3DBlob* error_blob = nullptr;
	const HRESULT hr = D3DCompileFromFile(L"Data/Shader/Compute/TestCompute.hlsl", nullptr,
		D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", "cs_5_0", kCompileFlags, 0,
		cs_blob.GetAddressOf(), &error_blob);

	if (FAILED(hr))
	{
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogError(std::string("TestCompute.hlsl compile failed: ")
				+ (error_blob ? static_cast<const char*>(error_blob->GetBufferPointer()) : "unknown"));
		}
		if (error_blob) { error_blob->Release(); }
		return false;
	}
#else
	if (FAILED(D3DReadFileToBlob(L"Data/Shader/Compute/TestCompute.cso", cs_blob.GetAddressOf())))
	{
		return false;
	}
#endif

	D3D12_COMPUTE_PIPELINE_STATE_DESC pso_desc{};
	pso_desc.pRootSignature = m_pRootSignature.Get();
	pso_desc.CS             = CD3DX12_SHADER_BYTECODE(cs_blob.Get());

	return SUCCEEDED(pDevice->CreateComputePipelineState(&pso_desc, IID_PPV_ARGS(m_pPipelineState.ReleaseAndGetAddressOf())));
}

// 出力UAV・読み戻しバッファ・COMPUTE型アロケータ/コマンドリストを作成する.
bool AsyncComputeDemo::Impl::CreateBuffersAndCommands(ID3D12Device* pDevice)
{
	const auto uav_props = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
	const auto uav_desc  = CD3DX12_RESOURCE_DESC::Buffer(kElementCount * sizeof(float), D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
	if (FAILED(pDevice->CreateCommittedResource(&uav_props, D3D12_HEAP_FLAG_NONE, &uav_desc,
		D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(m_pOutputBuffer.ReleaseAndGetAddressOf()))))
	{
		return false;
	}

	const auto readback_props = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_READBACK);
	const auto readback_desc  = CD3DX12_RESOURCE_DESC::Buffer(kElementCount * sizeof(float));
	if (FAILED(pDevice->CreateCommittedResource(&readback_props, D3D12_HEAP_FLAG_NONE, &readback_desc,
		D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(m_pReadbackBuffer.ReleaseAndGetAddressOf()))))
	{
		return false;
	}

	if (FAILED(pDevice->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_COMPUTE, IID_PPV_ARGS(m_pAllocator.ReleaseAndGetAddressOf()))))
	{
		return false;
	}

	if (FAILED(pDevice->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_COMPUTE,
		m_pAllocator.Get(), m_pPipelineState.Get(), IID_PPV_ARGS(m_pCommandList.ReleaseAndGetAddressOf()))))
	{
		return false;
	}

	return SUCCEEDED(m_pCommandList->Close());
}

// コンピュート処理のGPU所要時間を計るタイムスタンプクエリ(2スロット)と読み戻し先を作成する.
void AsyncComputeDemo::Impl::CreateTimestampResources(ID3D12Device* pDevice)
{
	D3D12_QUERY_HEAP_DESC heap_desc{};
	heap_desc.Type     = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
	heap_desc.Count    = 2; // [0]=記録開始, [1]=記録終了.
	heap_desc.NodeMask = 0;

	if (FAILED(pDevice->CreateQueryHeap(&heap_desc, IID_PPV_ARGS(m_pTimestampHeap.ReleaseAndGetAddressOf()))))
	{
		return;
	}

	const auto props = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_READBACK);
	const auto desc  = CD3DX12_RESOURCE_DESC::Buffer(sizeof(std::uint64_t) * 2);
	if (FAILED(pDevice->CreateCommittedResource(&props, D3D12_HEAP_FLAG_NONE, &desc,
		D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(m_pTimestampReadback.ReleaseAndGetAddressOf()))))
	{
		m_pTimestampHeap.Reset();
		return;
	}

	if (FAILED(m_pTimestampReadback->Map(0, nullptr, reinterpret_cast<void**>(&m_pMappedTimestamps))))
	{
		m_pTimestampHeap.Reset();
		m_pTimestampReadback.Reset();
		m_pMappedTimestamps = nullptr;
	}
}

// コンピュートキューへ計算を記録・発行する.
bool AsyncComputeDemo::Impl::Execute(DirectX12& Dx12)
{
#if _DEBUG
	ComputeCpuTrace& trace = GetComputeCpuTrace();
	ComputeCpuTrace::Scope total{ trace, "execute.total", TraceFrame() };
#endif
	ID3D12CommandQueue* p_compute_queue = Dx12.GetComputeQueue();
	ID3D12Fence*        p_fence         = Dx12.GetComputeFence();
	if (!p_compute_queue || !p_fence) { return false; }

	// タイムスタンプ周波数はキューごとに取得する(初回のみ).
	if (m_TimestampFrequency == 0) {
#if _DEBUG
		ComputeCpuTrace::Scope stage{ trace, "timestamp.frequency", TraceFrame() };
		const HRESULT hr = p_compute_queue->GetTimestampFrequency(&m_TimestampFrequency);
		stage.SetHr(hr);
		stage.SetResult(static_cast<long long>(m_TimestampFrequency));
#else
		p_compute_queue->GetTimestampFrequency(&m_TimestampFrequency);
#endif
	}

	// 前回実行の完了を待ってからアロケータを再利用する(単一アロケータ運用のため).
	const UINT64 completed = p_fence->GetCompletedValue();
	if (m_PendingFenceValue > 0 && completed < m_PendingFenceValue && m_FenceEvent)
	{
		{
#if _DEBUG
			ComputeCpuTrace::Scope stage{ trace, "fence.set_event", TraceFrame() };
			const HRESULT hr = p_fence->SetEventOnCompletion(m_PendingFenceValue, m_FenceEvent);
			stage.SetHr(hr);
#else
			p_fence->SetEventOnCompletion(m_PendingFenceValue, m_FenceEvent);
#endif
		}
		{
#if _DEBUG
			ComputeCpuTrace::Scope stage{ trace, "fence.wait", TraceFrame() };
			const DWORD result = WaitForSingleObject(m_FenceEvent, INFINITE);
			stage.SetResult(result);
#else
			WaitForSingleObject(m_FenceEvent, INFINITE);
#endif
		}
	}

	HRESULT reset_hr = S_OK;
	{
#if _DEBUG
		ComputeCpuTrace::Scope stage{ trace, "allocator.reset", TraceFrame() };
#endif
		reset_hr = m_pAllocator->Reset();
#if _DEBUG
		stage.SetHr(reset_hr);
#endif
	}
	if (FAILED(reset_hr)) { return false; }
	{
#if _DEBUG
		ComputeCpuTrace::Scope stage{ trace, "command_list.reset", TraceFrame() };
#endif
		reset_hr = m_pCommandList->Reset(m_pAllocator.Get(), m_pPipelineState.Get());
#if _DEBUG
		stage.SetHr(reset_hr);
#endif
	}
	if (FAILED(reset_hr)) { return false; }

	m_pCommandList->SetComputeRootSignature(m_pRootSignature.Get());
	m_pCommandList->SetPipelineState(m_pPipelineState.Get());
	m_pCommandList->SetComputeRootUnorderedAccessView(0, m_pOutputBuffer->GetGPUVirtualAddress());

	// GPU所要時間の計測開始(ディスパッチ直前).
	if (m_pTimestampHeap)
	{
		m_pCommandList->EndQuery(m_pTimestampHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0);
	}

	// バリア: COMMON → UNORDERED_ACCESS.
	const D3D12_RESOURCE_BARRIER to_uav = CD3DX12_RESOURCE_BARRIER::Transition(
		m_pOutputBuffer.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
	m_pCommandList->ResourceBarrier(1, &to_uav);

	m_pCommandList->Dispatch(kDispatchGroups, 1, 1);

	// UAVバリア(書き込み完了の保証).
	const D3D12_RESOURCE_BARRIER uav_barrier = CD3DX12_RESOURCE_BARRIER::UAV(m_pOutputBuffer.Get());
	m_pCommandList->ResourceBarrier(1, &uav_barrier);

	// バリア: UNORDERED_ACCESS → COPY_SOURCE(読み戻しのため).
	const D3D12_RESOURCE_BARRIER to_copy_src = CD3DX12_RESOURCE_BARRIER::Transition(
		m_pOutputBuffer.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
	m_pCommandList->ResourceBarrier(1, &to_copy_src);

	m_pCommandList->CopyResource(m_pReadbackBuffer.Get(), m_pOutputBuffer.Get());

	// 計測終了とクエリ解決(読み戻しコピーまで含めた所要時間).
	if (m_pTimestampHeap)
	{
		m_pCommandList->EndQuery(m_pTimestampHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 1);
		m_pCommandList->ResolveQueryData(m_pTimestampHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP,
			0, 2, m_pTimestampReadback.Get(), 0);
	}

	HRESULT close_hr = S_OK;
	{
#if _DEBUG
		ComputeCpuTrace::Scope stage{ trace, "command_list.close", TraceFrame() };
#endif
		close_hr = m_pCommandList->Close();
#if _DEBUG
		stage.SetHr(close_hr);
#endif
	}
	if (FAILED(close_hr)) { return false; }

	ID3D12CommandList* lists[] = { m_pCommandList.Get() };
	{
#if _DEBUG
		ComputeCpuTrace::Scope stage{ trace, "queue.execute", TraceFrame() };
#endif
		p_compute_queue->ExecuteCommandLists(1, lists);
	}

	// コンピュートキューからフェンスをシグナルし、グラフィックスキューに完了待ちを挿入する
	// (キュー間同期: グラフィックス側が結果を使う場合はこの待ちの後に参照する).
	{
#if _DEBUG
		ComputeCpuTrace::Scope stage{ trace, "compute.signal", TraceFrame() };
#endif
		m_PendingFenceValue = Dx12.SignalComputeFence();
#if _DEBUG
		stage.SetResult(static_cast<long long>(m_PendingFenceValue));
#endif
	}
	{
#if _DEBUG
		ComputeCpuTrace::Scope stage{ trace, "graphics.wait", TraceFrame() };
#endif
		Dx12.GraphicsWaitComputeFence(m_PendingFenceValue);
	}

	return true;
}

// フェンス完了後に読み戻しバッファを検証し、結果をログへ出力する.
void AsyncComputeDemo::Impl::Verify()
{
#if _DEBUG
	ComputeCpuTrace& trace = GetComputeCpuTrace();
	ComputeCpuTrace::Scope total{ trace, "verify.total", TraceFrame() };
#endif
	float* p_mapped = nullptr;
	HRESULT map_hr = S_OK;
	{
#if _DEBUG
		ComputeCpuTrace::Scope stage{ trace, "readback.map", TraceFrame() };
#endif
		map_hr = m_pReadbackBuffer->Map(0, nullptr, reinterpret_cast<void**>(&p_mapped));
#if _DEBUG
		stage.SetHr(map_hr);
#endif
	}
	if (FAILED(map_hr) || !p_mapped) { return; }

	int correct = 0;
	for (UINT i = 0; i < kElementCount; ++i)
	{
		const float expected = 1.0f + static_cast<float>(i) * 2.0f;
		if (p_mapped[i] == expected) { ++correct; }
	}

	m_pReadbackBuffer->Unmap(0, nullptr);
	++m_RunCount;

	// 記録開始/終了タイトスタンプ差分をミリ秒へ変換する(未計測環境では負値のまま省略).
	float compute_gpu_ms = -1.0f;
	if (m_pMappedTimestamps && m_TimestampFrequency > 0 && m_pMappedTimestamps[1] > m_pMappedTimestamps[0])
	{
		compute_gpu_ms = static_cast<float>(
			static_cast<double>(m_pMappedTimestamps[1] - m_pMappedTimestamps[0])
			/ static_cast<double>(m_TimestampFrequency) * 1000.0);
	}

	if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>())
	{
		const std::string gpu_text = (compute_gpu_ms >= 0.0f)
			? (", compute GPU " + std::to_string(compute_gpu_ms) + "ms")
			: "";
		const std::string message = (correct == static_cast<int>(kElementCount))
			? ("AsyncCompute verified: " + std::to_string(correct) + "/" + std::to_string(kElementCount)
				+ " correct (run #" + std::to_string(m_RunCount) + gpu_text + ")")
			: ("AsyncCompute MISMATCH: " + std::to_string(correct) + "/" + std::to_string(kElementCount) + gpu_text);
		p_debug_log->LogInfo(message);
	}
}

AsyncComputeDemo::~AsyncComputeDemo() = default;

void AsyncComputeDemo::Impl::Tick(DirectX12& Dx12)
{
	++m_FrameCounter;
#if _DEBUG
	ComputeCpuTrace::Scope total{ GetComputeCpuTrace(), "tick.total", TraceFrame() };
#endif

	if (m_InFlight)
	{
		// コンピュート完了(フェンス到達)後に読み戻して検証する.
		ID3D12Fence* p_fence = Dx12.GetComputeFence();
		if (!p_fence || m_PendingFenceValue == 0 || p_fence->GetCompletedValue() < m_PendingFenceValue) { return; }

		Verify();
		m_InFlight = false;
		return;
	}

	if (m_FrameCounter % kIntervalFrames != 0) { return; }
	if (!Execute(Dx12)) { return; }

	m_InFlight = true;
}

// ----- 外部インターフェース -----

bool AsyncComputeDemo::Initialize(struct ID3D12Device* pDevice, class DirectX12& Dx12)
{
	if (!m_Impl) { m_Impl = std::make_unique<Impl>(); }
	return m_Impl->Initialize(pDevice);
}

void AsyncComputeDemo::Tick(class DirectX12& Dx12)
{
	if (m_Impl) { m_Impl->Tick(Dx12); }
}
