#include "Profiler.h"

#include <vector>

#include "ImGui/imgui.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "00_Game/00_GameLoop/Time/Time.h"

namespace {
	// GPUスコープの割当(ラベル→タイムスタンプ開始インデックス).
	// インデックスは開始/終了の2つ組で割り当てる(0-1, 2-3, ...).
	struct GpuScope
	{
		std::string Label;
		UINT        StartIndex = 0;
		UINT        EndIndex   = 0;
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
}

Profiler& Profiler::Instance()
{
	static Profiler instance;
	return instance;
}

void Profiler::BeginFrame()
{
	m_CpuMilliseconds.clear();
}

void Profiler::RecordCpuMilliseconds(const char* pLabel, float Milliseconds)
{
	if (!pLabel) { return; }
	m_CpuMilliseconds[pLabel] = Milliseconds;
}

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
		start_index = static_cast<UINT>(scopes.size()) * 2u;
		table.emplace(pLabel, static_cast<UINT>(scopes.size()));
		scopes.push_back({ pLabel, start_index, start_index + 1 });
	}

	p_dx12->WriteGpuTimestamp(start_index);
}

void Profiler::GpuEnd(const char* pLabel)
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!pLabel || !p_dx12 || !p_dx12->IsGpuProfilingAvailable()) { return; }

	const auto& table = GpuSlotTable();
	const auto it = table.find(pLabel);
	if (it == table.end()) { return; }

	p_dx12->WriteGpuTimestamp(it->second * 2u + 1u);
}

void Profiler::DrawImGui()
{
	if (!m_bOpen) { return; }

	// 表示だけ間引く(計測自体は毎フレーム継続する).
	m_DisplayRefreshTimer += GameTime::GetDeltaTime();
	if (m_DisplayRefreshTimer >= kDisplayRefreshInterval)
	{
		m_DisplayRefreshTimer -= kDisplayRefreshInterval;
		const float delta_time = GameTime::GetDeltaTime();
		m_DisplayFps = (delta_time > 0.0f) ? (1.0f / delta_time) : 0.0f;
		m_DisplayDeltaMs = delta_time * 1000.0f;
		m_DisplayCpuMilliseconds = m_CpuMilliseconds;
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

	if (!ImGui::Begin("Profiler", &m_bOpen)) { ImGui::End(); return; }

	// FPS・デルタタイム(旧DebugHudから統合. 常時表示のため折り畳み不要).
	ImGui::Text("FPS: %.1f (%.3f ms)", m_DisplayFps, m_DisplayDeltaMs);
	ImGui::Separator();

	if (ImGui::CollapsingHeader("CPU", ImGuiTreeNodeFlags_DefaultOpen))
	{
		for (const auto& [label, ms] : m_DisplayCpuMilliseconds)
		{
			ImGui::Text("%-16s %8.3f ms", label.c_str(), ms);
		}
	}

	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (p_dx12 && p_dx12->IsGpuProfilingAvailable() && ImGui::CollapsingHeader("GPU", ImGuiTreeNodeFlags_DefaultOpen))
	{
		for (const auto& [label, gpu_ms] : m_DisplayGpuMilliseconds)
		{
			if (gpu_ms >= 0.0f) {
				ImGui::Text("%-16s %8.3f ms", label.c_str(), gpu_ms);
			}
			else {
				ImGui::Text("%-16s %s", label.c_str(), IMGUI_JP("(計測中)"));
			}
		}
	}

	ImGui::End();
}

// ===== ScopedTimer =====

Profiler::ScopedTimer::ScopedTimer(const char* pLabel)
	: m_pLabel(pLabel)
	, m_Start(std::chrono::high_resolution_clock::now())
{
}

Profiler::ScopedTimer::~ScopedTimer()
{
	const auto end = std::chrono::high_resolution_clock::now();
	const float milliseconds = std::chrono::duration<float, std::milli>(end - m_Start).count();
	Instance().RecordCpuMilliseconds(m_pLabel, milliseconds);
}
