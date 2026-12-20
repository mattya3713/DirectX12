#include "stdafx.h"
#include "HrcDemoScene.h"

#if _DEBUG

#include <algorithm>
#include <bit>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include <d3dcompiler.h>
#include <DirectXTex.h>
#include <objbase.h>

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/Profiling/Profiler.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "DirectXTex/Common/d3dx12.h"

namespace
{
	constexpr UINT TEXTURE_SIZE = 128;
	constexpr UINT THREAD_GROUPS = TEXTURE_SIZE / 8;
	constexpr auto INPUT_STATE = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
	constexpr auto DISPLAY_STATE = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	constexpr char INPUT_TIMING[] = "GPU:HRC Inputs";
	constexpr char HRC_TIMING[] = "GPU:HRC Cascades";
	constexpr UINT PROBE_PHASE_FRAMES = 45;
	constexpr UINT PROBE_WARMUP = 12;

	struct ProbePhase
	{
		const wchar_t* pFile;
		UINT Lights;
		float LightX;
		float WallY;
		bool IsOccluding;
	};

	constexpr ProbePhase PROBE_PHASES[] = {
		{ L"01-occlusion-on.png", 1, 0.22f, 0.50f, true },
		{ L"02-occlusion-off.png", 1, 0.22f, 0.50f, false },
		{ L"03-light-moved.png", 1, 0.36f, 0.50f, true },
		{ L"04-wall-moved.png", 1, 0.22f, 0.77f, true },
		{ L"05-four-lights.png", 4, 0.22f, 0.50f, true },
		{ L"06-eight-lights.png", 8, 0.22f, 0.50f, true }
	};

	// 発光、遮蔽、表示の各テクスチャをUAV付きで作成.
	MyComPtr<ID3D12Resource> CreateTexture(ID3D12Device& Device, DXGI_FORMAT Format, D3D12_RESOURCE_STATES ReadState)
	{
		const CD3DX12_HEAP_PROPERTIES heap{ D3D12_HEAP_TYPE_DEFAULT };
		const auto desc = CD3DX12_RESOURCE_DESC::Tex2D(Format, TEXTURE_SIZE, TEXTURE_SIZE, 1, 1, 1, 0,
			D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
		MyComPtr<ID3D12Resource> texture{};
		if (FAILED(Device.CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, ReadState,
			nullptr, IID_PPV_ARGS(texture.GetAddressOf())))) {
			throw std::runtime_error("HRC demo texture could not be allocated.");
		}
		return texture;
	}

	// 入力生成または表示変換のPSOを作成.
	MyComPtr<ID3D12PipelineState> CreatePipeline(ID3D12Device& Device, ID3D12RootSignature& Root, const char* pEntry)
	{
		MyComPtr<ID3DBlob> code{};
		MyComPtr<ID3DBlob> errors{};
		if (FAILED(D3DCompileFromFile(L"Data/Shader/Compute/HrcDemo.hlsl", nullptr, nullptr, pEntry,
			"cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, code.GetAddressOf(), errors.GetAddressOf()))) {
			throw std::runtime_error(errors ? static_cast<const char*>(errors->GetBufferPointer()) : pEntry);
		}
		D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
		desc.pRootSignature = &Root;
		desc.CS = CD3DX12_SHADER_BYTECODE(code.Get());
		MyComPtr<ID3D12PipelineState> pipeline{};
		if (FAILED(Device.CreateComputePipelineState(&desc, IID_PPV_ARGS(pipeline.GetAddressOf())))) {
			throw std::runtime_error("HRC demo PSO could not be created.");
		}
		return pipeline;
	}
}

// 初期化.
HrcDemoScene::HrcDemoScene()
	: m_Hrc               {}
	, m_cpViews           {}
	, m_cpEmission        {}
	, m_cpMask            {}
	, m_cpDisplay         {}
	, m_cpRoot            {}
	, m_cpGenerate        {}
	, m_cpToneMap         {}
	, m_PreviewImage      { 0 }
	, m_Error             {}
	, m_LightCount        { 1 }
	, m_Light             { 0.22f, 0.50f }
	, m_Wall              { 0.51f, 0.50f }
	, m_IsOcclusionEnabled{ true }
	, m_ProbePath         {}
	, m_ProbeFrame        { 0 }
{
}

// 非表示起動時のみ証拠出力先を取得.
void HrcDemoScene::Initialize()
{
	wchar_t path[MAX_PATH]{};
	const DWORD length = GetEnvironmentVariableW(L"SENZAN_HRC_PREVIEW", path, MAX_PATH);
	if (length == 0) { return; }
	if (length >= MAX_PATH || !std::filesystem::is_directory(path)) {
		throw std::runtime_error("SENZAN_HRC_PREVIEW must name an existing output directory.");
	}
	STARTUPINFOW startup{};
	GetStartupInfoW(&startup);
	if (!(startup.dwFlags & STARTF_USESHOWWINDOW) || startup.wShowWindow != SW_HIDE) {
		throw std::runtime_error("The HRC probe requires a hidden launch.");
	}
	ImGui::GetIO().IniFilename = nullptr;
	m_ProbePath = path;
	std::ofstream csv{ m_ProbePath / "gpu-timestamps.csv" };
	csv << "phase,lights,frame,input_ms,hrc_ms\n";
	if (!csv) { throw std::runtime_error("Cannot start the HRC timing log."); }
}

// 描画用の資源を確保.
void HrcDemoScene::Create()
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	try {
		CreateGraphics(*p_dx12->GetDevice().Get());
	}
	catch (const std::exception& Error) {
		if (!m_ProbePath.empty()) { throw; }
		m_Error = Error.what();
	}
}

// プレビューの表示とデモ入力.
void HrcDemoScene::Update()
{
	if (!m_ProbePath.empty()) { AdvanceProbe(*ServiceLocator::Get<DirectX12>()); }

	ImGui::SetNextWindowPos(ImVec2(274.0f, 20.0f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(610.0f, 660.0f), ImGuiCond_FirstUseEver);
	if (ImGui::Begin("HRC 2D")) {
		if (!m_Error.empty()) {
			ImGui::TextWrapped("%s", m_Error.c_str());
		}
		else {
			ImGui::Checkbox(IMGUI_JP("遮蔽"), &m_IsOcclusionEnabled);
			ImGui::SameLine();
			constexpr UINT counts[] = { 1, 4, 8 };
			int choice = m_LightCount == 1 ? 0 : (m_LightCount == 4 ? 1 : 2);
			ImGui::SetNextItemWidth(80.0f);
			if (ImGui::Combo(IMGUI_JP("光源数"), &choice, "1\0" "4\0" "8\0")) {
				m_LightCount = counts[choice];
			}
			ImGui::SameLine();
			ImGui::Text("%u x %u", TEXTURE_SIZE, TEXTURE_SIZE);

			ImGui::SliderFloat2(IMGUI_JP("主光源"), m_Light, 0.08f, 0.92f, "%.2f");
			ImGui::SliderFloat2(IMGUI_JP("遮蔽物"), m_Wall, 0.05f, 0.95f, "%.2f");
			const auto available = ImGui::GetContentRegionAvail();
			const float side = std::min({ available.x, available.y, 544.0f });
			if (side > 0.0f) {
				ImGui::Image(reinterpret_cast<ImTextureID>(m_PreviewImage), ImVec2(side, side));
			}
		}
	}
	ImGui::End();
}

// 更新後の処理なし.
void HrcDemoScene::LateUpdate()
{
}

// デモの入力生成、HRC、表示色変換を順に記録.
void HrcDemoScene::Draw()
{
	if (!m_Error.empty()) { return; }
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	auto commands = p_dx12->GetCommandList();
	auto& profiler = Profiler::Instance();
	const bool is_probe = !m_ProbePath.empty();
	if (is_probe && m_ProbeFrame % PROBE_PHASE_FRAMES >= PROBE_WARMUP) {
		const UINT phase = (m_ProbeFrame - 1) / PROBE_PHASE_FRAMES;
		std::ofstream csv{ m_ProbePath / "gpu-timestamps.csv", std::ios::app };
		csv << phase + 1 << ',' << m_LightCount << ',' << m_ProbeFrame << ','
			<< profiler.ReadCompletedGpuScope(INPUT_TIMING) << ',' << profiler.ReadCompletedGpuScope(HRC_TIMING) << '\n';
	}
	const UINT stride = p_dx12->GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	const auto start = m_cpViews->GetGPUDescriptorHandleForHeapStart();
	ID3D12DescriptorHeap* p_heaps[] = { m_cpViews.Get() };
	const UINT parameters[] = {
		TEXTURE_SIZE, m_LightCount, std::bit_cast<UINT>(m_Light[0]), std::bit_cast<UINT>(m_Light[1]),
		std::bit_cast<UINT>(m_Wall[0]), std::bit_cast<UINT>(m_Wall[1]), m_IsOcclusionEnabled ? 1u : 0u
	};

	// 入力生成を単独で計測. デモの幾何形状は照明クラスへ渡さない.
	if (is_probe) { profiler.GpuBegin(INPUT_TIMING); }
	const D3D12_RESOURCE_BARRIER input_write[] = {
		CD3DX12_RESOURCE_BARRIER::Transition(m_cpEmission.Get(), INPUT_STATE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS),
		CD3DX12_RESOURCE_BARRIER::Transition(m_cpMask.Get(), INPUT_STATE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS)
	};
	commands->ResourceBarrier(2, input_write);
	commands->SetDescriptorHeaps(1, p_heaps);
	commands->SetComputeRootSignature(m_cpRoot.Get());
	commands->SetComputeRoot32BitConstants(0, 7, parameters, 0);
	commands->SetComputeRootDescriptorTable(2, start);
	commands->SetComputeRootDescriptorTable(3, CD3DX12_GPU_DESCRIPTOR_HANDLE(start, 1, stride));
	commands->SetPipelineState(m_cpGenerate.Get());
	commands->Dispatch(THREAD_GROUPS, THREAD_GROUPS, 1);
	const D3D12_RESOURCE_BARRIER input_read[] = {
		CD3DX12_RESOURCE_BARRIER::Transition(m_cpEmission.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, INPUT_STATE),
		CD3DX12_RESOURCE_BARRIER::Transition(m_cpMask.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, INPUT_STATE)
	};
	commands->ResourceBarrier(2, input_read);
	if (is_probe) { profiler.GpuEnd(INPUT_TIMING); }

	if (is_probe) { profiler.GpuBegin(HRC_TIMING); }
	m_Hrc.Record(*commands.Get());
	if (is_probe) { profiler.GpuEnd(HRC_TIMING); }

	// ImGuiの通常描画前に線形照明を表示色へ変換する.
	const auto display_write = CD3DX12_RESOURCE_BARRIER::Transition(m_cpDisplay.Get(), DISPLAY_STATE,
		D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
	commands->ResourceBarrier(1, &display_write);
	commands->SetDescriptorHeaps(1, p_heaps);
	commands->SetComputeRootSignature(m_cpRoot.Get());
	commands->SetComputeRoot32BitConstants(0, 7, parameters, 0);
	commands->SetComputeRootDescriptorTable(1, CD3DX12_GPU_DESCRIPTOR_HANDLE(start, 2, stride));
	commands->SetComputeRootDescriptorTable(2, CD3DX12_GPU_DESCRIPTOR_HANDLE(start, 3, stride));
	commands->SetPipelineState(m_cpToneMap.Get());
	commands->Dispatch(THREAD_GROUPS, THREAD_GROUPS, 1);
	const auto display_read = CD3DX12_RESOURCE_BARRIER::Transition(m_cpDisplay.Get(),
		D3D12_RESOURCE_STATE_UNORDERED_ACCESS, DISPLAY_STATE);
	commands->ResourceBarrier(1, &display_read);
}

// 入力SRVをHRCに渡し、表示テクスチャをImGuiへ登録.
void HrcDemoScene::CreateGraphics(ID3D12Device& Device)
{
	m_cpEmission = CreateTexture(Device, DXGI_FORMAT_R16G16B16A16_FLOAT, INPUT_STATE);
	m_cpMask = CreateTexture(Device, DXGI_FORMAT_R16_FLOAT, INPUT_STATE);
	m_cpDisplay = CreateTexture(Device, DXGI_FORMAT_R8G8B8A8_UNORM, DISPLAY_STATE);

	D3D12_DESCRIPTOR_HEAP_DESC heap{};
	heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
	heap.NumDescriptors = 2;
	MyComPtr<ID3D12DescriptorHeap> input_views{};
	if (FAILED(Device.CreateDescriptorHeap(&heap, IID_PPV_ARGS(input_views.GetAddressOf())))) {
		throw std::runtime_error("HRC input views could not be created.");
	}
	const UINT stride = Device.GetDescriptorHandleIncrementSize(heap.Type);
	const auto emission_srv = input_views->GetCPUDescriptorHandleForHeapStart();
	const auto mask_srv = CD3DX12_CPU_DESCRIPTOR_HANDLE(emission_srv, 1, stride);
	Device.CreateShaderResourceView(m_cpEmission.Get(), nullptr, emission_srv);
	Device.CreateShaderResourceView(m_cpMask.Get(), nullptr, mask_srv);
	m_Hrc.Initialize(Device, { TEXTURE_SIZE, emission_srv, mask_srv });

	heap.NumDescriptors = 4;
	heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	if (FAILED(Device.CreateDescriptorHeap(&heap, IID_PPV_ARGS(m_cpViews.GetAddressOf())))) {
		throw std::runtime_error("HRC demo views could not be created.");
	}
	const auto start = m_cpViews->GetCPUDescriptorHandleForHeapStart();
	Device.CreateUnorderedAccessView(m_cpEmission.Get(), nullptr, nullptr, start);
	Device.CreateUnorderedAccessView(m_cpMask.Get(), nullptr, nullptr, CD3DX12_CPU_DESCRIPTOR_HANDLE(start, 1, stride));
	Device.CreateShaderResourceView(m_Hrc.GetLightingTexture(), nullptr, CD3DX12_CPU_DESCRIPTOR_HANDLE(start, 2, stride));
	Device.CreateUnorderedAccessView(m_cpDisplay.Get(), nullptr, nullptr, CD3DX12_CPU_DESCRIPTOR_HANDLE(start, 3, stride));

	CD3DX12_DESCRIPTOR_RANGE ranges[3]{};
	ranges[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
	ranges[1].Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0);
	ranges[2].Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 1);
	CD3DX12_ROOT_PARAMETER parameters[4]{};
	parameters[0].InitAsConstants(7, 0);
	for (UINT index = 0; index < 3; ++index) {
		parameters[index + 1].InitAsDescriptorTable(1, &ranges[index]);
	}
	const CD3DX12_ROOT_SIGNATURE_DESC desc{ 4, parameters };
	MyComPtr<ID3DBlob> signature{};
	if (FAILED(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, signature.GetAddressOf(), nullptr))
		|| FAILED(Device.CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
			IID_PPV_ARGS(m_cpRoot.GetAddressOf())))) {
		throw std::runtime_error("HRC demo root signature could not be created.");
	}
	m_cpGenerate = CreatePipeline(Device, *m_cpRoot.Get(), "Generate");
	m_cpToneMap = CreatePipeline(Device, *m_cpRoot.Get(), "Display");

	ImGuiManager* p_imgui = ServiceLocator::Get<ImGuiManager>();
	Device.CreateShaderResourceView(m_cpDisplay.Get(), nullptr, p_imgui->GetHrcTextureCpuHandle());
	m_PreviewImage = p_imgui->GetHrcTextureGpuHandle().ptr;
}

// 非表示QAで描画済みのバックバッファを読み戻す. 通常操作では通らない.
void HrcDemoScene::AdvanceProbe(DirectX12& Dx12)
{
	const UINT phase = m_ProbeFrame / PROBE_PHASE_FRAMES;
	if (m_ProbeFrame != 0 && m_ProbeFrame % PROBE_PHASE_FRAMES == 0) {
		Dx12.WaitForGPU();
		D3D12_COMMAND_QUEUE_DESC desc{};
		desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
		MyComPtr<ID3D12CommandQueue> queue{};
		auto device = Dx12.GetDevice();
		if (FAILED(device->CreateCommandQueue(&desc, IID_PPV_ARGS(queue.GetAddressOf())))) {
			throw std::runtime_error("Cannot create the HRC capture queue.");
		}
		DirectX::ScratchImage image{};
		const auto path = m_ProbePath / PROBE_PHASES[phase - 1].pFile;
		if (FAILED(DirectX::CaptureTexture(queue.Get(), Dx12.GetBackBuffer(Dx12.GetFrameIndex()), false,
			image, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_PRESENT)) || image.GetImageCount() != 1) {
			throw std::runtime_error("Cannot read back the HRC preview frame.");
		}
		const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		if (FAILED(apartment) && apartment != RPC_E_CHANGED_MODE) {
			throw std::runtime_error("Cannot initialize WIC for the HRC preview.");
		}
		const HRESULT saved = DirectX::SaveToWICFile(*image.GetImages(), DirectX::WIC_FLAGS_NONE,
			DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG), path.c_str());
		if (SUCCEEDED(apartment)) { CoUninitialize(); }
		if (FAILED(saved)) { throw std::runtime_error("Cannot save the HRC preview frame."); }
	}
	if (phase >= std::size(PROBE_PHASES)) {
		PostQuitMessage(0);
		m_ProbePath.clear();
		return;
	}
	const auto& settings = PROBE_PHASES[phase];
	m_LightCount = settings.Lights;
	m_Light[0] = settings.LightX;
	m_Wall[1] = settings.WallY;
	m_IsOcclusionEnabled = settings.IsOccluding;
	++m_ProbeFrame;
}

#endif
