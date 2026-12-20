#include "stdafx.h"
#include "Hrc2D.h"

#include <bit>
#include <stdexcept>
#include <string>

#include <d3dcompiler.h>

#include "DirectXTex/Common/d3dx12.h"

namespace
{
	constexpr UINT THREADS = 8;
	constexpr DXGI_FORMAT LIGHTING_FORMAT = DXGI_FORMAT_R16G16B16A16_FLOAT;
	constexpr auto READ_STATE = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;

	// エントリーポイントごとにPSOを作る.
	MyComPtr<ID3D12PipelineState> CreatePipeline(ID3D12Device& Device, ID3D12RootSignature& Root,
		const char* pEntry, const wchar_t* pBinary)
	{
		MyComPtr<ID3DBlob> code{};
#if _DEBUG
		(void)pBinary;
		MyComPtr<ID3DBlob> errors{};
		if (FAILED(D3DCompileFromFile(L"Data/Shader/Compute/Hrc2D.hlsl", nullptr, nullptr, pEntry,
			"cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, code.GetAddressOf(), errors.GetAddressOf()))) {
			throw std::runtime_error(errors ? static_cast<const char*>(errors->GetBufferPointer()) : pEntry);
		}
#else
		if (FAILED(D3DReadFileToBlob(pBinary, code.GetAddressOf()))) {
			throw std::runtime_error(std::string("HRC shader could not be loaded: ") + pEntry);
		}
#endif
		D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
		desc.pRootSignature = &Root;
		desc.CS = CD3DX12_SHADER_BYTECODE(code.Get());
		MyComPtr<ID3D12PipelineState> pipeline{};
		if (FAILED(Device.CreateComputePipelineState(&desc, IID_PPV_ARGS(pipeline.GetAddressOf())))) {
			throw std::runtime_error(std::string("HRC pipeline could not be created: ") + pEntry);
		}
		return pipeline;
	}
}

// 初期化.
Hrc2D::Hrc2D()
	: m_cpViews    {}
	, m_cpRoot     {}
	, m_cpSeed     {}
	, m_cpMergeUp  {}
	, m_cpTop      {}
	, m_cpMergeDown{}
	, m_cpResolve  {}
	, m_Intervals  {}
	, m_Fluence    {}
	, m_Lighting   {}
	, m_Size       { 0 }
	, m_ViewStride { 0 }
{
}

// 入力ビュー、PSO、各段のテクスチャを準備.
void Hrc2D::Initialize(ID3D12Device& Device, const InputViews& Inputs)
{
	if (!std::has_single_bit(Inputs.Size) || Inputs.Size < 16 || Inputs.Size > 256
		|| Inputs.Emission.ptr == 0 || Inputs.Occlusion.ptr == 0) {
		throw std::invalid_argument("HRC expects two SRVs and a square power-of-two size from 16 to 256.");
	}
	m_Size = Inputs.Size;
	m_ViewStride = Device.GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	const UINT levels = std::bit_width(m_Size);
	D3D12_DESCRIPTOR_HEAP_DESC heap{};
	heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
	heap.NumDescriptors = 2 + 2 * (levels + 3);
	heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	if (FAILED(Device.CreateDescriptorHeap(&heap, IID_PPV_ARGS(m_cpViews.ReleaseAndGetAddressOf())))) {
		throw std::runtime_error("HRC descriptor heap could not be created.");
	}
	const auto cpu_start = m_cpViews->GetCPUDescriptorHandleForHeapStart();
	Device.CopyDescriptorsSimple(1, cpu_start, Inputs.Emission, heap.Type);
	Device.CopyDescriptorsSimple(1, CD3DX12_CPU_DESCRIPTOR_HANDLE(cpu_start, 1, m_ViewStride), Inputs.Occlusion, heap.Type);

	// 各テーブルを1ビューに限定し、段ごとに読み元を切り替える.
	CD3DX12_DESCRIPTOR_RANGE ranges[6]{};
	CD3DX12_ROOT_PARAMETER parameters[7]{};
	parameters[0].InitAsConstants(2, 0);
	for (UINT index = 0; index < 5; ++index) {
		ranges[index].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, index);
		parameters[index + 1].InitAsDescriptorTable(1, &ranges[index]);
	}
	ranges[5].Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0);
	parameters[6].InitAsDescriptorTable(1, &ranges[5]);
	const CD3DX12_ROOT_SIGNATURE_DESC root_desc{ 7, parameters };
	MyComPtr<ID3DBlob> signature{};
	if (FAILED(D3D12SerializeRootSignature(&root_desc, D3D_ROOT_SIGNATURE_VERSION_1, signature.GetAddressOf(), nullptr))
		|| FAILED(Device.CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
			IID_PPV_ARGS(m_cpRoot.ReleaseAndGetAddressOf())))) {
		throw std::runtime_error("HRC root signature could not be created.");
	}

	m_cpSeed = CreatePipeline(Device, *m_cpRoot.Get(), "Seed", L"Data/Shader/Compute/Hrc2D_Seed.cso");
	m_cpMergeUp = CreatePipeline(Device, *m_cpRoot.Get(), "MergeUp", L"Data/Shader/Compute/Hrc2D_MergeUp.cso");
	m_cpTop = CreatePipeline(Device, *m_cpRoot.Get(), "Top", L"Data/Shader/Compute/Hrc2D_Top.cso");
	m_cpMergeDown = CreatePipeline(Device, *m_cpRoot.Get(), "MergeDown", L"Data/Shader/Compute/Hrc2D_MergeDown.cso");
	m_cpResolve = CreatePipeline(Device, *m_cpRoot.Get(), "Resolve", L"Data/Shader/Compute/Hrc2D_Resolve.cso");

	// 方向ごとの格子を縦に並べる. 区間には円錐の両端があるため行あたりに1本ずつ余分に持つ.
	m_Intervals.clear();
	m_Intervals.reserve(levels);
	UINT view = 2;
	for (UINT span = 1; span <= m_Size; span *= 2) {
		m_Intervals.push_back(CreateSurface(Device, m_Size + m_Size / span, 4 * m_Size, view));
		view += 2;
	}
	for (auto& fluence : m_Fluence) {
		fluence = CreateSurface(Device, m_Size, 4 * m_Size, view);
		view += 2;
	}
	m_Lighting = CreateSurface(Device, m_Size, m_Size, view);
}

// 区間を上へ結合し、境界から画素へ伝播.
void Hrc2D::Record(ID3D12GraphicsCommandList& Commands) const
{
	ID3D12DescriptorHeap* p_views[] = { m_cpViews.Get() };
	Commands.SetDescriptorHeaps(1, p_views);
	Commands.SetComputeRootSignature(m_cpRoot.Get());
	Commands.SetComputeRootDescriptorTable(1, GpuView(0));
	Commands.SetComputeRootDescriptorTable(2, GpuView(1));
	Dispatch(Commands, *m_cpSeed.Get(), m_Intervals.front(), 1);

	const UINT last = static_cast<UINT>(m_Intervals.size()) - 1;
	for (UINT level = 1; level <= last; ++level) {
		Commands.SetComputeRootDescriptorTable(3, GpuView(m_Intervals[level - 1].ViewIndex));
		Dispatch(Commands, *m_cpMergeUp.Get(), m_Intervals[level], 1u << level);
	}
	Commands.SetComputeRootDescriptorTable(3, GpuView(m_Intervals.back().ViewIndex));
	Dispatch(Commands, *m_cpTop.Get(), m_Fluence[0], m_Size);
	UINT read = 0;
	for (UINT level = last; level > 0; --level) {
		Commands.SetComputeRootDescriptorTable(3, GpuView(m_Intervals[level - 1].ViewIndex));
		Commands.SetComputeRootDescriptorTable(4, GpuView(m_Intervals[level].ViewIndex));
		Commands.SetComputeRootDescriptorTable(5, GpuView(m_Fluence[read].ViewIndex));
		read ^= 1u;
		Dispatch(Commands, *m_cpMergeDown.Get(), m_Fluence[read], 1u << (level - 1));
	}
	Commands.SetComputeRootDescriptorTable(5, GpuView(m_Fluence[read].ViewIndex));
	Dispatch(Commands, *m_cpResolve.Get(), m_Lighting, 1);
}

// 1枚の作業テクスチャに固定のSRV/UAVを割り当てる.
Hrc2D::Surface Hrc2D::CreateSurface(ID3D12Device& Device, UINT Width, UINT Height, UINT Index) const
{
	Surface result{ {}, Index };
	const CD3DX12_HEAP_PROPERTIES heap{ D3D12_HEAP_TYPE_DEFAULT };
	const auto desc = CD3DX12_RESOURCE_DESC::Tex2D(LIGHTING_FORMAT, Width, Height, 1, 1, 1, 0,
		D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
	if (FAILED(Device.CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, READ_STATE, nullptr,
		IID_PPV_ARGS(result.Texture.GetAddressOf())))) {
		throw std::runtime_error("HRC working texture could not be allocated.");
	}
	const auto start = m_cpViews->GetCPUDescriptorHandleForHeapStart();
	Device.CreateShaderResourceView(result.Texture.Get(), nullptr, CD3DX12_CPU_DESCRIPTOR_HANDLE(start, Index, m_ViewStride));
	Device.CreateUnorderedAccessView(result.Texture.Get(), nullptr, nullptr,
		CD3DX12_CPU_DESCRIPTOR_HANDLE(start, Index + 1, m_ViewStride));
	return result;
}

// GPU側のビュー位置を取得.
D3D12_GPU_DESCRIPTOR_HANDLE Hrc2D::GpuView(UINT Index) const noexcept
{
	return CD3DX12_GPU_DESCRIPTOR_HANDLE(m_cpViews->GetGPUDescriptorHandleForHeapStart(), Index, m_ViewStride);
}

// UAVへ書き出し、次段が読む前に遷移する.
void Hrc2D::Dispatch(ID3D12GraphicsCommandList& Commands, ID3D12PipelineState& Pipeline,
	const Surface& Target, UINT Span) const
{
	const auto to_write = CD3DX12_RESOURCE_BARRIER::Transition(Target.Texture.Get(), READ_STATE,
		D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
	Commands.ResourceBarrier(1, &to_write);
	Commands.SetPipelineState(&Pipeline);
	const UINT constants[] = { m_Size, Span };
	Commands.SetComputeRoot32BitConstants(0, 2, constants, 0);
	Commands.SetComputeRootDescriptorTable(6, GpuView(Target.ViewIndex + 1));
	const auto desc = Target.Texture->GetDesc();
	Commands.Dispatch((static_cast<UINT>(desc.Width) + THREADS - 1) / THREADS,
		(desc.Height + THREADS - 1) / THREADS, 1);
	const auto to_read = CD3DX12_RESOURCE_BARRIER::Transition(Target.Texture.Get(),
		D3D12_RESOURCE_STATE_UNORDERED_ACCESS, READ_STATE);
	Commands.ResourceBarrier(1, &to_read);
}
