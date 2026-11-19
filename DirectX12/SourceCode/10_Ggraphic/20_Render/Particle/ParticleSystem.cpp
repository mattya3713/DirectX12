#include "stdafx.h"
#include "ParticleSystem.h"
#include "10_Ggraphic/20_Render/Sprite/SpriteRenderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <stdexcept>
#include <utility>
#include <d3dcompiler.h>

#include <d3d12.h>
#include "..\..\..\..\Data\Library\DirectXTex\Common\d3dx12.h"

#include "10_Device/DirectX/DirectX12.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "99_Utility/ComPtr/ComPtr.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {

	// パーティクル描画の頂点(CPU側でビルボード展開したワールド座標+色).
	struct ParticleVertex
	{
		DirectX::XMFLOAT3 Position;
		DirectX::XMFLOAT4 Color;
	};

	constexpr std::array<std::size_t, 6> QUAD_VERTEX_ORDER{ 0, 1, 2, 0, 2, 3 }; // 四角形を作る2三角形の頂点順.
	constexpr std::size_t VERTICES_PER_QUAD      = QUAD_VERTEX_ORDER.size();
	constexpr std::size_t MAX_BILLBOARD_QUADS    = 1024; // リボンと粒子で共有する描画上限.
	constexpr std::size_t MAX_VERTEX_COUNT       = MAX_BILLBOARD_QUADS * VERTICES_PER_QUAD;
	constexpr float FADE_START_RATIO             = 0.5f; // 寿命の後半でフェード開始.

	// 描画パイプライン(プロセス単位で1つ. ParticleSystemが複数生成されても共有).
	MyComPtr<ID3D12RootSignature>& GetRootSignature()
	{
		static MyComPtr<ID3D12RootSignature> s_pRootSignature;
		return s_pRootSignature;
	}

	MyComPtr<ID3D12PipelineState>& GetPipelineState()
	{
		static MyComPtr<ID3D12PipelineState> s_pPipelineState;
		return s_pPipelineState;
	}

	// 動的頂点バッファ(フレームスロットごとに保持する).
	MyComPtr<ID3D12Resource>& GetDynamicVertexBuffer(UINT FrameIndex)
	{
		static MyComPtr<ID3D12Resource> s_pBuffers[DirectX12::FrameBufferCount];
		return s_pBuffers[FrameIndex];
	}

	ParticleVertex** GetMappedVertices(UINT FrameIndex)
	{
		static ParticleVertex* s_pMapped[DirectX12::FrameBufferCount] = {};
		return &s_pMapped[FrameIndex];
	}

	HRESULT CompileShaderFromFile(const std::wstring& FilePath, LPCSTR EntryPoint, LPCSTR Target, ID3DBlob** ShaderBlob)
	{
		ID3DBlob* error_blob = nullptr;
		const HRESULT result = D3DCompileFromFile(
			FilePath.c_str(),
			nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
			EntryPoint, Target,
			D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION,
			0, ShaderBlob, &error_blob
		);

		if (error_blob) { error_blob->Release(); }

		return result;
	}
}

// 初期化.
ParticleSystem::LegacyHitInstance::LegacyHitInstance() noexcept
	: m_Sprites      {}
	, m_Position     {}
	, m_SpatialScale { 1.0f }
	, m_Age          { 0.0f }
	, m_IsActive     { false }
{
}

// ヒット演出の初期姿勢と色を決める.
bool ParticleSystem::LegacyHitInstance::Start(const DirectX::XMFLOAT3& Position, float SpatialScale, bool IsRed, std::uint32_t& RandomState) noexcept
{
	if (!IsFinite(Position) || !std::isfinite(SpatialScale) || SpatialScale <= 0.0f) { return false; }
	// 2ビューで同じ姿勢と色を使うため、乱数は開始時に確定する.
	LegacyHitInstance next{};
	std::uint32_t random = RandomState;
	next.m_Position = {
		Position.x + Range(random, -1.2f, 1.2f) * SpatialScale,
		Position.y + (1.5f + Range(random, -1.2f, 1.2f)) * SpatialScale,
		Position.z + Range(random, -1.2f, 1.2f) * SpatialScale
	};
	if (!IsFinite(next.m_Position)) { return false; }
	const DirectX::XMFLOAT3 euler = {
		Range(random, 0.0f, DirectX::XM_2PI), Range(random, 0.0f, DirectX::XM_2PI), Range(random, 0.0f, DirectX::XM_2PI)
	};
	const DirectX::XMMATRIX parent = DirectX::XMMatrixRotationRollPitchYaw(euler.x, euler.y, euler.z);
	for (size_t i = 0; i < next.m_Sprites.size(); ++i) {
		Sample& sprite = next.m_Sprites[i];
		sprite.Birth = i < 2 ? 0.0f : static_cast<float>(i - 2) * 2.0f;
		sprite.Life = i < 2 ? 20.0f : 10.0f;
		sprite.Acceleration = i == 0 ? 0.05f : (i == 1 ? 0.0f : Range(random, 0.056f, 0.064f));
		if (i == 0) {
			sprite.StartColor = IsRed ? DirectX::XMFLOAT4{ 1.0f, Channel(random, 0, 60), Channel(random, 0, 60), 1.0f } :
				DirectX::XMFLOAT4{ 1.0f, 120.0f / 255.0f, 60.0f / 255.0f, 1.0f };
			sprite.EndColor = { 1.0f, 200.0f / 255.0f, 200.0f / 255.0f, 0.0f };
		}
		else if (i == 1) {
			sprite.StartColor = IsRed ? DirectX::XMFLOAT4{ 1.0f, Channel(random, 0, 20), Channel(random, 0, 20), 200.0f / 255.0f } :
				DirectX::XMFLOAT4{ 1.0f, 1.0f, 100.0f / 255.0f, 200.0f / 255.0f };
			sprite.EndColor = IsRed ? DirectX::XMFLOAT4{ Channel(random, 254, 255), Channel(random, 60, 255), Channel(random, 60, 255), 0.0f } :
				DirectX::XMFLOAT4{ 1.0f, 1.0f, 1.0f, 0.0f };
		}
		else {
			sprite.StartColor = { Channel(random, 215, 255), IsRed ? Channel(random, 60, 184) : Channel(random, 120, 200),
				Channel(random, 60, 140), 200.0f / 255.0f };
			sprite.EndColor = { 1.0f, 1.0f, 1.0f, 0.0f };
		}
		if (i != 1) {
			const float node_z = i == 0 ? -DirectX::XM_PIDIV4 : Range(random, -DirectX::XM_PI, DirectX::XM_PI);
			const DirectX::XMMATRIX rotation = DirectX::XMMatrixMultiply(DirectX::XMMatrixRotationZ(node_z), parent);
			DirectX::XMFLOAT3 axis{};
			DirectX::XMStoreFloat3(&axis, rotation.r[1]);
			const float length = std::sqrt(axis.x * axis.x + axis.y * axis.y);
			if (length > 1.0e-6f) { sprite.RollX = axis.x / length; sprite.RollY = axis.y / length; }
		}
	}
	next.m_SpatialScale = SpatialScale;
	next.m_IsActive = true;
	*this = next;
	RandomState = random;
	return true;
}

// 演出の経過時間を進め、寿命を過ぎたら止める.
void ParticleSystem::LegacyHitInstance::Update(float Seconds) noexcept
{
	if (!m_IsActive || !std::isfinite(Seconds) || Seconds <= 0.0f) { return; }
	if (Seconds >= 20.0f / 60.0f - m_Age) { m_IsActive = false; return; }
	m_Age += Seconds;
}

// 指定したスプライトの頂点と色を作る.
bool ParticleSystem::LegacyHitInstance::WriteQuad(size_t SpriteIndex, const DirectX::XMFLOAT3& CameraRight, const DirectX::XMFLOAT3& CameraUp,
	DirectX::XMFLOAT3 (&Corners)[4], DirectX::XMFLOAT4& Color) const noexcept
{
	if (!m_IsActive || SpriteIndex >= m_Sprites.size() || !IsFinite(CameraRight) || !IsFinite(CameraUp)) { return false; }
	const DirectX::XMVECTOR basis_cross = DirectX::XMVector3Cross(DirectX::XMLoadFloat3(&CameraRight), DirectX::XMLoadFloat3(&CameraUp));
	const float basis_area = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(basis_cross));
	if (!std::isfinite(basis_area) || basis_area <= 0.0f) { return false; }
	const Sample& sprite = m_Sprites[SpriteIndex];
	const float frames = m_Age * 60.0f - sprite.Birth;
	if (frames < 0.0f || frames >= sprite.Life) { return false; }
	const float width = (SpriteIndex == 1 ? 0.25f * frames : (SpriteIndex == 0 ? 0.8f : 0.5f)) * m_SpatialScale;
	const float height = (SpriteIndex == 1 ? 0.25f * frames : 0.5f * sprite.Acceleration * frames * frames) * m_SpatialScale;
	if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0f || height <= 0.0f) { return false; }
	const float easing = Ease(frames / sprite.Life, SpriteIndex == 0 ? -30.0f : 0.0f,
		SpriteIndex == 0 ? 30.0f : (SpriteIndex == 1 ? 10.0f : 20.0f));
	const DirectX::XMFLOAT4 color = {
		sprite.StartColor.x + (sprite.EndColor.x - sprite.StartColor.x) * easing,
		sprite.StartColor.y + (sprite.EndColor.y - sprite.StartColor.y) * easing,
		sprite.StartColor.z + (sprite.EndColor.z - sprite.StartColor.z) * easing,
		sprite.StartColor.w + (sprite.EndColor.w - sprite.StartColor.w) * easing
	};
	if (color.w <= 0.0f) { return false; }
	const DirectX::XMFLOAT3 right = {
		(CameraRight.x * sprite.RollY - CameraUp.x * sprite.RollX) * width * 0.5f,
		(CameraRight.y * sprite.RollY - CameraUp.y * sprite.RollX) * width * 0.5f,
		(CameraRight.z * sprite.RollY - CameraUp.z * sprite.RollX) * width * 0.5f
	};
	const DirectX::XMFLOAT3 up = {
		(CameraRight.x * sprite.RollX + CameraUp.x * sprite.RollY) * height * 0.5f,
		(CameraRight.y * sprite.RollX + CameraUp.y * sprite.RollY) * height * 0.5f,
		(CameraRight.z * sprite.RollX + CameraUp.z * sprite.RollY) * height * 0.5f
	};
	const DirectX::XMFLOAT3 corners[4] = {
		{ m_Position.x - right.x + up.x, m_Position.y - right.y + up.y, m_Position.z - right.z + up.z },
		{ m_Position.x + right.x + up.x, m_Position.y + right.y + up.y, m_Position.z + right.z + up.z },
		{ m_Position.x + right.x - up.x, m_Position.y + right.y - up.y, m_Position.z + right.z - up.z },
		{ m_Position.x - right.x - up.x, m_Position.y - right.y - up.y, m_Position.z - right.z - up.z }
	};
	for (const DirectX::XMFLOAT3& corner : corners) { if (!IsFinite(corner)) { return false; } }
	for (size_t i = 0; i < 4; ++i) { Corners[i] = corners[i]; }
	Color = color;
	return true;
}

// 位置の各成分が有限か確認する.
bool ParticleSystem::LegacyHitInstance::IsFinite(const DirectX::XMFLOAT3& Value) noexcept
{
	return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z);
}

// 乱数の状態を進める.
std::uint32_t ParticleSystem::LegacyHitInstance::Next(std::uint32_t& State) noexcept
{
	if (State == 0) { State = 0x6D2B79F5u; }
	State ^= State << 13;
	State ^= State >> 17;
	State ^= State << 5;
	return State;
}

// 指定範囲の実数を生成する.
float ParticleSystem::LegacyHitInstance::Range(std::uint32_t& State, float Low, float High) noexcept
{
	return Low + (High - Low) * (static_cast<float>(Next(State) >> 8) / 16777215.0f);
}

// 色成分を0〜1に変換する.
float ParticleSystem::LegacyHitInstance::Channel(std::uint32_t& State, std::uint32_t Low, std::uint32_t High) noexcept
{
	return static_cast<float>(Low + Next(State) % (High - Low + 1u)) / 255.0f;
}

// 開始角と終了角から色の補間率を求める.
float ParticleSystem::LegacyHitInstance::Ease(float T, float StartAngle, float EndAngle) noexcept
{
	const float g1 = std::tan((StartAngle + 45.0f) * DirectX::XM_PI / 180.0f);
	const float g2 = std::tan((EndAngle + 45.0f) * DirectX::XM_PI / 180.0f);
	const float cubic = g1 + g2 - 2.0f;
	const float quadratic = 3.0f - 2.0f * g1 - g2;
	return std::clamp((cubic * T + quadratic) * T * T + g1 * T, 0.0f, 1.0f);
}

// 初期化.
ParticleSystem::ParticleSystem()
	: m_Pool                    {}
	, m_ParticlesToRelease      {}
	, m_Params                  {}
	, m_SlashRibbons            {}
	, m_LegacyHits              {}
	, m_LegacyHitRandomState    { 0x6D2B79F5u }
	, m_pLegacyHitLine          { nullptr }
	, m_pLegacyHitGlow          { nullptr }
	, m_LegacyFinisherEffects   {}
	, m_LegacyDodgeWave         {}
	, m_LegacyDodgeImpact       {}
	, m_LegacyDodgeRandomState  { 0x78B3D52Fu }
	, m_pLegacyDodgeLine        { nullptr }
	, m_LegacyFinisherPositions {}
	, m_LegacyFinisherUvs       {}
	, m_LegacyFinisherColors    {}
	, m_pLegacyFinisherLaser    { nullptr }
	, m_pLegacyFinisherAurora   { nullptr }
	, m_pLegacyFinisherParticle { nullptr }
{
}
// パイプライン(ルートシグネチャ/PSO/動的頂点バッファ)を構築する.
bool ParticleSystem::Initialize(ID3D12Device* pDevice)
{
	if (!pDevice) { return false; }

	if (GetRootSignature()) { return true; } // 既に構築済み(2度目以降は何もしない).

	// 完成するまで共有状態を更新しない.
	MyComPtr<ID3D12RootSignature> root_signature{};
	MyComPtr<ID3D12PipelineState> pipeline_state{};
	MyComPtr<ID3D12Resource> vertex_buffers[DirectX12::FrameBufferCount]{};
	ParticleVertex* mapped_vertices[DirectX12::FrameBufferCount]{};

	// ルートシグネチャ: SceneBuffer(b0)のルートCBVのみ(DirectX12が毎フレーム更新する共有バッファを指す).
	CD3DX12_ROOT_PARAMETER root_param{};
	root_param.InitAsConstantBufferView(0);

	D3D12_ROOT_SIGNATURE_DESC root_desc{};
	root_desc.Flags         = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
	root_desc.pParameters   = &root_param;
	root_desc.NumParameters = 1;

	MyComPtr<ID3DBlob> sig_blob(nullptr);
	MyComPtr<ID3DBlob> sig_error(nullptr);
	if (FAILED(D3D12SerializeRootSignature(&root_desc, D3D_ROOT_SIGNATURE_VERSION_1, sig_blob.GetAddressOf(), sig_error.GetAddressOf())))
	{
		return false;
	}
	if (FAILED(pDevice->CreateRootSignature(0, sig_blob->GetBufferPointer(), sig_blob->GetBufferSize(), IID_PPV_ARGS(root_signature.GetAddressOf()))))
	{
		return false;
	}

	// シェーダーコンパイル.
	MyComPtr<ID3DBlob> vs_blob(nullptr);
	MyComPtr<ID3DBlob> ps_blob(nullptr);
#if _DEBUG
	if (FAILED(CompileShaderFromFile(L"Data/Shader/Particle/ParticleVS.hlsl", "main", "vs_5_0", vs_blob.GetAddressOf()))) { return false; }
	if (FAILED(CompileShaderFromFile(L"Data/Shader/Particle/ParticlePS.hlsl", "main", "ps_5_0", ps_blob.GetAddressOf()))) { return false; }
#else
	if (FAILED(D3DReadFileToBlob(L"Data/Shader/Particle/ParticleVS.cso", vs_blob.GetAddressOf()))) { return false; }
	if (FAILED(D3DReadFileToBlob(L"Data/Shader/Particle/ParticlePS.cso", ps_blob.GetAddressOf()))) { return false; }
#endif

	D3D12_INPUT_ELEMENT_DESC input_layout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};

	D3D12_BLEND_DESC blend = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	blend.RenderTarget[0].BlendEnable = TRUE;
	blend.RenderTarget[0].SrcBlend    = D3D12_BLEND_SRC_ALPHA;
	blend.RenderTarget[0].DestBlend   = D3D12_BLEND_INV_SRC_ALPHA;
	blend.RenderTarget[0].BlendOp     = D3D12_BLEND_OP_ADD;
	// Game Viewの再合成で、半透明の端が背景を抜かないようにする.
	blend.RenderTarget[0].SrcBlendAlpha  = D3D12_BLEND_ONE;
	blend.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;

	D3D12_DEPTH_STENCIL_DESC depth = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	depth.DepthEnable    = TRUE;
	depth.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO; // 半透明のため深度書き込みはしない.

	D3D12_GRAPHICS_PIPELINE_STATE_DESC pso_desc{};
	pso_desc.InputLayout           = { input_layout, _countof(input_layout) };
	pso_desc.pRootSignature        = root_signature.Get();
	pso_desc.VS                    = CD3DX12_SHADER_BYTECODE(vs_blob.Get());
	pso_desc.PS                    = CD3DX12_SHADER_BYTECODE(ps_blob.Get());
	pso_desc.BlendState            = blend;
	pso_desc.DepthStencilState     = depth;
	pso_desc.RasterizerState       = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	pso_desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	pso_desc.SampleMask            = UINT_MAX;
	pso_desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	pso_desc.NumRenderTargets      = 1;
	pso_desc.RTVFormats[0]         = DXGI_FORMAT_R8G8B8A8_UNORM;
	pso_desc.DSVFormat             = DXGI_FORMAT_D32_FLOAT;
	pso_desc.SampleDesc.Count      = 1;

	if (FAILED(pDevice->CreateGraphicsPipelineState(&pso_desc, IID_PPV_ARGS(pipeline_state.GetAddressOf()))))
	{
		return false;
	}

	// 動的頂点バッファ(FrameBufferCount分. Mapしっぱなしで毎フレームCPU書き込み).
	for (UINT i = 0; i < DirectX12::FrameBufferCount; ++i)
	{
		const auto heap_props = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
		const auto res_desc   = CD3DX12_RESOURCE_DESC::Buffer(MAX_VERTEX_COUNT * sizeof(ParticleVertex));

		if (FAILED(pDevice->CreateCommittedResource(&heap_props, D3D12_HEAP_FLAG_NONE,
			&res_desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
			IID_PPV_ARGS(vertex_buffers[i].GetAddressOf()))))
		{
			return false;
		}

		if (FAILED(vertex_buffers[i]->Map(0, nullptr, reinterpret_cast<void**>(&mapped_vertices[i]))))
		{
			return false;
		}
	}

	// 描画側へは全スロットを揃えてから公開する.
	for (UINT i = 0; i < DirectX12::FrameBufferCount; ++i)
	{
		GetDynamicVertexBuffer(i) = std::move(vertex_buffers[i]);
		*GetMappedVertices(i) = mapped_vertices[i];
	}
	GetPipelineState() = std::move(pipeline_state);
	GetRootSignature() = std::move(root_signature);
	return true;
}

// パーティクルの寿命と位置、演出の経過時間を更新する.
void ParticleSystem::Update(float DeltaTime)
{
	m_ParticlesToRelease.clear();

	// 走査中のAcquire/Releaseは禁止(ObjectPoolの規約)のため、死んだものは後から解放する.
	m_Pool.ForEachActive([&](Particle& particle) {
		if (particle.LifeTime <= 0.0f) { m_ParticlesToRelease.push_back(&particle); return; }

		particle.LifeTime -= DeltaTime;
		particle.Velocity.y -= 9.8f * particle.GravityScale * DeltaTime;
		particle.Position.x += particle.Velocity.x * DeltaTime;
		particle.Position.y += particle.Velocity.y * DeltaTime;
		particle.Position.z += particle.Velocity.z * DeltaTime;

		if (particle.LifeTime <= 0.0f)
		{
			particle.LifeTime = 0.0f;
			m_ParticlesToRelease.push_back(&particle);
		}
	});

	ReleaseQueuedParticles();

	if (std::isfinite(DeltaTime) && DeltaTime > 0.0f)
	{
		for (SlashRibbon& ribbon : m_SlashRibbons) { ribbon.Update(DeltaTime); }
		for (LegacyHitInstance& instance : m_LegacyHits) { instance.Update(DeltaTime); }
		m_LegacyDodgeWave.Update(DeltaTime);
		m_LegacyDodgeImpact.Update(DeltaTime);
	}
}

void ParticleSystem::Draw()
{
	if (!GetPipelineState()) { return; }

	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>();
	if (!p_dx12 || !p_camera_manager) { return; }

	CameraBase* p_camera = p_camera_manager->GetActive();
	if (!p_camera) { return; }

	// アクティブカメラの右方向でビルボード展開する(縦軸はワールド上方向を使用).
	const DirectX::XMFLOAT3 camera_right = p_camera->GetRight();
	const DirectX::XMFLOAT3 world_up     = { 0.0f, 1.0f, 0.0f };

	const UINT frame_index = p_dx12->GetFrameIndex();
	ParticleVertex* p_vertices = *GetMappedVertices(frame_index);
	if (!p_vertices) { return; }

	size_t vertex_count = 0;

	// リボンはワールド空間のクアッドなので先に詰める(カメラ基準のビルボード計算は使わない).
	bool is_capacity_full = false;
	for (const SlashRibbon& ribbon : m_SlashRibbons)
	{
		if (!ribbon.IsActive()) { continue; }

		for (int segment = 0; segment < SlashRibbon::RIBBON_SEGMENT_COUNT; ++segment)
		{
			if (vertex_count + VERTICES_PER_QUAD > MAX_VERTEX_COUNT) { is_capacity_full = true; break; }

			DirectX::XMFLOAT3 positions[4]{};
			DirectX::XMFLOAT4 colors[4]{};
			if (!ribbon.WriteSegment(segment, positions, colors)) { continue; }

			for (const std::size_t corner : QUAD_VERTEX_ORDER)
			{
				p_vertices[vertex_count++] = { positions[corner], colors[corner] };
			}
		}

		if (is_capacity_full) { break; }
	}

	m_Pool.ForEachActive([&](const Particle& particle) {
		if (particle.LifeTime <= 0.0f || vertex_count + VERTICES_PER_QUAD > MAX_VERTEX_COUNT) { return; }

		// 寿命の後半でフェードさせる.
		const float life_ratio = (particle.MaxLifeTime > 0.0f) ? (particle.LifeTime / particle.MaxLifeTime) : 0.0f;
		const float alpha = std::min(1.0f, life_ratio / FADE_START_RATIO);
		const float half_size = particle.Size * 0.5f;

		const DirectX::XMFLOAT3 right = { camera_right.x * half_size, camera_right.y * half_size, camera_right.z * half_size };
		const DirectX::XMFLOAT3 up    = { world_up.x * half_size,    world_up.y * half_size,    world_up.z * half_size };

		// 左下/右下/右上/左上の4隅.
		const DirectX::XMFLOAT3 corners[4] = {
			{ particle.Position.x - right.x - up.x, particle.Position.y - right.y - up.y, particle.Position.z - right.z - up.z },
			{ particle.Position.x + right.x - up.x, particle.Position.y + right.y - up.y, particle.Position.z + right.z - up.z },
			{ particle.Position.x + right.x + up.x, particle.Position.y + right.y + up.y, particle.Position.z + right.z + up.z },
			{ particle.Position.x - right.x + up.x, particle.Position.y - right.y + up.y, particle.Position.z - right.z + up.z },
		};

		DirectX::XMFLOAT4 color = particle.Color;
		color.w *= alpha;

		for (const std::size_t corner : QUAD_VERTEX_ORDER)
		{
			p_vertices[vertex_count++] = { corners[corner], color };
		}
	});

	if (vertex_count == 0) { return; }

	ID3D12GraphicsCommandList* p_cmd_list = p_dx12->GetCommandList().Get();
	if (!p_cmd_list) { return; }

	ID3D12Resource* p_scene_cb = p_dx12->GetSceneConstantBuffer();

	p_cmd_list->SetGraphicsRootSignature(GetRootSignature().Get());
	p_cmd_list->SetGraphicsRootConstantBufferView(0, p_scene_cb ? p_scene_cb->GetGPUVirtualAddress() : 0);
	p_cmd_list->SetPipelineState(GetPipelineState().Get());

	const D3D12_VERTEX_BUFFER_VIEW vb_view{
		GetDynamicVertexBuffer(frame_index)->GetGPUVirtualAddress(),
		MAX_VERTEX_COUNT * sizeof(ParticleVertex),
		sizeof(ParticleVertex),
	};
	p_cmd_list->IASetVertexBuffers(0, 1, &vb_view);
	p_cmd_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	p_cmd_list->DrawInstanced(static_cast<UINT>(vertex_count), 1, 0, 0);
}

// 現在パラメータでヒットエフェクトを発生させる.
void ParticleSystem::SpawnHitEffect(const DirectX::XMFLOAT3& Position)
{
	Emit(Position, m_Params);
}

void ParticleSystem::SpawnLegacyHitEffect(const DirectX::XMFLOAT3& Contact, float SpatialScale, bool IsRed)
{
	std::array<size_t, 3> free_slots{};
	size_t free_count = 0;
	for (size_t i = 0; i < m_LegacyHits.size(); ++i) {
		if (m_LegacyHits[i].IsActive()) { continue; }
		free_slots[free_count++] = i;
		if (free_count == free_slots.size()) { break; }
	}
	if (free_count != free_slots.size()) { return; }
	std::array<LegacyHitInstance, 3> instances{};
	std::uint32_t random = m_LegacyHitRandomState;
	for (LegacyHitInstance& instance : instances) {
		if (!instance.Start(Contact, SpatialScale, IsRed, random)) { return; }
	}
	for (size_t i = 0; i < instances.size(); ++i) { m_LegacyHits[free_slots[i]] = instances[i]; }
	m_LegacyHitRandomState = random;
}

void ParticleSystem::SetLegacyHitTextures(ID3D12Resource* pLine, ID3D12Resource* pGlow) noexcept
{
	m_pLegacyHitLine = pLine;
	m_pLegacyHitGlow = pGlow;
}

void ParticleSystem::DrawLegacyHitEffects(SpriteRenderer& Renderer, const DirectX::XMFLOAT3& CameraRight, const DirectX::XMFLOAT3& CameraUp) const
{
	if (!m_pLegacyHitLine || !m_pLegacyHitGlow) { return; }
	for (const LegacyHitInstance& instance : m_LegacyHits) {
		if (!instance.IsActive()) { continue; }
		for (size_t i = 0; i < 6; ++i) {
			DirectX::XMFLOAT3 corners[4]{};
			DirectX::XMFLOAT4 color{};
			if (instance.WriteQuad(i, CameraRight, CameraUp, corners, color)) {
				Renderer.DrawEffectQuad(i == 1 ? m_pLegacyHitGlow : m_pLegacyHitLine, corners, color);
			}
		}
	}
}

bool ParticleSystem::StartLegacyDodgeWave(const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& Target, float EffectScale) noexcept
{
	if (!m_pLegacyDodgeLine || !m_pLegacyHitLine || !m_pLegacyHitGlow || m_LegacyFinisherEffects.IsStarted()) { return false; }
	LegacyDodgeWave wave;
	LegacyDodgeImpact impact;
	std::uint32_t random = m_LegacyDodgeRandomState;
	if (!wave.Start(Start, Target, EffectScale) || !impact.Start(Start, Target, EffectScale, random)) {
		ClearLegacyDodgeWave();
		return false;
	}
	m_LegacyDodgeWave = wave;
	m_LegacyDodgeImpact = impact;
	m_LegacyDodgeRandomState = random;
	return true;
}

void ParticleSystem::DrawBossGroundRing(SpriteRenderer& Renderer, const DirectX::XMFLOAT3& Center, float Radius, DirectX::XMFLOAT4 Color) const
{
	if (!std::isfinite(Radius) || Radius <= 0.0f) { return; }
	// 押し出し球と地面の交線.
	const float squared = Radius * Radius - Center.y * Center.y;
	if (squared <= 0.0f) { return; }
	if (!m_pLegacyDodgeLine) { throw std::runtime_error("Boss push texture is unavailable."); }
	const float radius = std::sqrt(squared);
	constexpr std::size_t SEGMENT_COUNT{ 64 };
	constexpr float HALF_WIDTH{ 0.15f };
	constexpr float GROUND_HEIGHT{ 0.03f };
	constexpr std::array<DirectX::XMFLOAT2, 4> QUAD_UVS{
		DirectX::XMFLOAT2{ 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f }
	};

	// 円周方向は半径や位置に依存しないため、継ぎ目を含めて一度だけ計算する.
	static const auto directions = [] {
		std::array<DirectX::XMFLOAT2, SEGMENT_COUNT + 1> points{};
		for (std::size_t i{ 0 }; i < points.size(); ++i)
		{
			const float angle = static_cast<float>(i) * DirectX::XM_2PI / static_cast<float>(SEGMENT_COUNT);
			points[i] = { std::cos(angle), std::sin(angle) };
		}
		return points;
	}();

	const float inner_radius = radius - HALF_WIDTH;
	const float outer_radius = radius + HALF_WIDTH;
	std::array<DirectX::XMFLOAT3, SEGMENT_COUNT * 4> positions{};
	std::array<DirectX::XMFLOAT2, SEGMENT_COUNT * 4> uvs{};
	std::array<DirectX::XMFLOAT4, SEGMENT_COUNT * 4> colors{};
	colors.fill(Color);
	for (std::size_t i{ 0 }; i < SEGMENT_COUNT; ++i)
	{
		const auto& first = directions[i];
		const auto& next = directions[i + 1];
		const std::size_t base{ i * QUAD_UVS.size() };
		positions[base]     = { Center.x + first.x * inner_radius, GROUND_HEIGHT, Center.z + first.y * inner_radius };
		positions[base + 1] = { Center.x + next.x  * inner_radius, GROUND_HEIGHT, Center.z + next.y  * inner_radius };
		positions[base + 2] = { Center.x + next.x  * outer_radius, GROUND_HEIGHT, Center.z + next.y  * outer_radius };
		positions[base + 3] = { Center.x + first.x * outer_radius, GROUND_HEIGHT, Center.z + first.y * outer_radius };
		std::copy(QUAD_UVS.begin(), QUAD_UVS.end(), uvs.begin() + base);
	}
	if (!Renderer.DrawEffectQuads(m_pLegacyDodgeLine, positions, uvs, colors, true))
	{
		throw std::runtime_error("Boss push ring submission failed.");
	}
}

void ParticleSystem::DrawBossLaser(SpriteRenderer& Renderer, const DirectX::XMFLOAT3& Start,
	const DirectX::XMFLOAT3& End, float Radius, const DirectX::XMFLOAT3& CameraRight) const
{
	if (!std::isfinite(Radius) || Radius <= 0.0f) { return; }
	if (!m_pLegacyDodgeLine) { throw std::runtime_error("Boss laser texture is unavailable."); }
	const DirectX::XMVECTOR start = DirectX::XMLoadFloat3(&Start);
	const DirectX::XMVECTOR end = DirectX::XMLoadFloat3(&End);
	const DirectX::XMVECTOR delta = DirectX::XMVectorSubtract(end, start);
	const float length_sq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(delta));
	if (!std::isfinite(length_sq) || length_sq <= 1e-8f) { return; }
	const DirectX::XMVECTOR axis = DirectX::XMVector3Normalize(delta);
	const DirectX::XMVECTOR camera_right = DirectX::XMLoadFloat3(&CameraRight);
	DirectX::XMVECTOR right = DirectX::XMVectorSubtract(camera_right,
		DirectX::XMVectorMultiply(axis, DirectX::XMVector3Dot(camera_right, axis)));
	const float right_sq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(right));
	if (!std::isfinite(right_sq) || right_sq <= 1e-8f) { return; }
	right = DirectX::XMVectorScale(DirectX::XMVector3Normalize(right), Radius);
	const DirectX::XMVECTOR cap = DirectX::XMVectorScale(axis, Radius);
	const DirectX::XMVECTOR bottom = DirectX::XMVectorSubtract(start, cap);
	const DirectX::XMVECTOR top = DirectX::XMVectorAdd(end, cap);
	std::array<DirectX::XMFLOAT3, 4> corners{};
	DirectX::XMStoreFloat3(&corners[0], DirectX::XMVectorSubtract(top, right));
	DirectX::XMStoreFloat3(&corners[1], DirectX::XMVectorAdd(top, right));
	DirectX::XMStoreFloat3(&corners[2], DirectX::XMVectorAdd(bottom, right));
	DirectX::XMStoreFloat3(&corners[3], DirectX::XMVectorSubtract(bottom, right));
	// Line01の透明余白を除き、発光部分を判定幅へ合わせる.
	constexpr float line_top = 24.0f / 64.0f;
	constexpr float line_bottom = 39.0f / 64.0f;
	constexpr std::array<DirectX::XMFLOAT2, 4> uvs{
		DirectX::XMFLOAT2{0,line_bottom}, {0,line_top}, {1,line_top}, {1,line_bottom} };
	const std::array<DirectX::XMFLOAT4, 4> colors{
		DirectX::XMFLOAT4{0.7f,0.3f,1.0f,0.85f}, {0.7f,0.3f,1.0f,0.85f},
		{0.7f,0.3f,1.0f,0.85f}, {0.7f,0.3f,1.0f,0.85f} };
	if (!Renderer.DrawEffectQuads(m_pLegacyDodgeLine, corners, uvs, colors, true))
	{
		throw std::runtime_error("Boss laser submission failed.");
	}
}

void ParticleSystem::DrawLegacyDodgeWave(SpriteRenderer& Renderer, const DirectX::XMFLOAT3& CameraRight, const DirectX::XMFLOAT3& CameraUp)
{
	if (!m_LegacyDodgeWave.IsActive() && !m_LegacyDodgeImpact.IsActive()) { return; }
	const std::size_t expected_vertices = m_LegacyDodgeWave.CountQuads() * 4;
	const std::size_t count = m_LegacyDodgeWave.WriteQuads(
		m_LegacyFinisherPositions, m_LegacyFinisherUvs, m_LegacyFinisherColors);
	if (count != expected_vertices || !m_pLegacyDodgeLine) {
		throw std::runtime_error("Legacy dodge wave geometry or texture is unavailable.");
	}
	if (count != 0 && !Renderer.DrawEffectQuads(m_pLegacyDodgeLine,
		std::span<const DirectX::XMFLOAT3>(m_LegacyFinisherPositions).first(count),
		std::span<const DirectX::XMFLOAT2>(m_LegacyFinisherUvs).first(count),
		std::span<const DirectX::XMFLOAT4>(m_LegacyFinisherColors).first(count), true)) {
		throw std::runtime_error("Legacy dodge wave batch submission failed.");
	}
	if (!m_LegacyDodgeImpact.IsActive()) { return; }
	const std::array<ID3D12Resource*, 2> textures{ m_pLegacyHitLine, m_pLegacyHitGlow };
	for (std::size_t material = 0; material < textures.size(); ++material) {
		std::size_t vertices = 0;
		for (std::size_t sprite = 0; sprite < LegacyDodgeImpact::SPRITE_COUNT; ++sprite) {
			if (LegacyDodgeImpact::IsGlow(sprite) != (material == 1)) { continue; }
			DirectX::XMFLOAT3 corners[4];
			DirectX::XMFLOAT4 color;
			if (!m_LegacyDodgeImpact.WriteQuad(sprite, CameraRight, CameraUp, corners, color)) { continue; }
			constexpr std::array<DirectX::XMFLOAT2, 4> uvs{ DirectX::XMFLOAT2{0,0}, {1,0}, {1,1}, {0,1} };
			for (std::size_t corner = 0; corner < 4; ++corner, ++vertices) {
				m_LegacyFinisherPositions[vertices] = corners[corner];
				m_LegacyFinisherUvs[vertices] = uvs[corner];
				m_LegacyFinisherColors[vertices] = color;
			}
		}
		if (vertices != 0 && (!textures[material] || !Renderer.DrawEffectQuads(textures[material],
			std::span<const DirectX::XMFLOAT3>(m_LegacyFinisherPositions).first(vertices),
			std::span<const DirectX::XMFLOAT2>(m_LegacyFinisherUvs).first(vertices),
			std::span<const DirectX::XMFLOAT4>(m_LegacyFinisherColors).first(vertices), true))) {
			throw std::runtime_error("Legacy dodge impact batch submission failed.");
		}
	}
}

bool ParticleSystem::StartLegacyFinisherEffects(const DirectX::XMFLOAT3& Position, float WorldUnitScale) noexcept
{
	// 必殺と同じ頂点枠を使うため、回避反撃を残さない.
	ClearLegacyDodgeWave();
	return m_LegacyFinisherEffects.Start(Position, WorldUnitScale);
}

bool ParticleSystem::TriggerLegacyFinisherFinal(const DirectX::XMFLOAT3& Position, float Elapsed) noexcept
{
	return m_LegacyFinisherEffects.TriggerFinal(Position, Elapsed);
}

bool ParticleSystem::TriggerLegacyFinisherFinish(const DirectX::XMFLOAT3& Position, float Elapsed) noexcept
{
	return m_LegacyFinisherEffects.TriggerFinish(Position, Elapsed);
}

void ParticleSystem::SetLegacyFinisherElapsed(float Elapsed) noexcept
{
	m_LegacyFinisherEffects.SetElapsed(Elapsed);
}

void ParticleSystem::SetLegacyFinisherTextures(ID3D12Resource* pLaser, ID3D12Resource* pAurora, ID3D12Resource* pParticle) noexcept
{
	m_pLegacyFinisherLaser = pLaser;
	m_pLegacyFinisherAurora = pAurora;
	m_pLegacyFinisherParticle = pParticle;
}

// 必殺技の素材を確認し、光線、リング、粒子の順に描画する.
void ParticleSystem::DrawLegacyFinisherEffects(SpriteRenderer& Renderer, const DirectX::XMFLOAT3& CameraRight,
	const DirectX::XMFLOAT3& CameraUp, bool RingsEnabled)
{
	using Texture = LegacyFinisherEffects::Texture;
	struct Batch
	{
		Texture Material;
		ID3D12Resource* pTexture;
		std::size_t VertexCount;
	};
	Batch batches[] = {
		{ Texture::Laser,    m_pLegacyFinisherLaser,    0 },
		{ Texture::Aurora,   m_pLegacyFinisherAurora,   0 },
		{ Texture::Particle, m_pLegacyFinisherParticle, 0 }
	};

	// 描画前に全素材のテクスチャを確認する.
	for (Batch& batch : batches) {
		if (!RingsEnabled && batch.Material == Texture::Aurora) { continue; }
		batch.VertexCount = m_LegacyFinisherEffects.CountQuads(batch.Material) * 4;
		if (batch.VertexCount != 0 && !batch.pTexture) {
			throw std::runtime_error("Legacy finisher effect texture is unavailable.");
		}
	}

	for (const Batch& batch : batches) {
		if (batch.VertexCount == 0) { continue; }
		const std::size_t vertex_count = m_LegacyFinisherEffects.WriteQuads(batch.Material,
			m_LegacyFinisherPositions, m_LegacyFinisherUvs, m_LegacyFinisherColors, CameraRight, CameraUp);
		if (vertex_count != batch.VertexCount) {
			throw std::runtime_error("Legacy finisher effect geometry is incomplete.");
		}
		if (vertex_count > m_LegacyFinisherPositions.size()) {
			throw std::runtime_error("Legacy finisher effect scratch capacity exceeded.");
		}
		if (!Renderer.DrawEffectQuads(batch.pTexture,
			std::span<const DirectX::XMFLOAT3>(m_LegacyFinisherPositions).first(vertex_count),
			std::span<const DirectX::XMFLOAT2>(m_LegacyFinisherUvs).first(vertex_count),
			std::span<const DirectX::XMFLOAT4>(m_LegacyFinisherColors).first(vertex_count), true)) {
			throw std::runtime_error("Legacy finisher effect batch submission failed.");
		}
	}
}

// 全パーティクルとスラッシュリボンを消す(EditorのStop/Reset用).
void ParticleSystem::ClearParticles()
{
	m_ParticlesToRelease.clear();
	m_Pool.ForEachActive([&](Particle& particle) { m_ParticlesToRelease.push_back(&particle); });
	ReleaseQueuedParticles();

	for (SlashRibbon& ribbon : m_SlashRibbons) { ribbon = SlashRibbon{}; }
	for (LegacyHitInstance& instance : m_LegacyHits) { instance = LegacyHitInstance{}; }
	m_LegacyFinisherEffects.Clear();
	ClearLegacyDodgeWave();
}

// 空きスロットがあればスラッシュリボンを開始する(使用中のスロットは上書きしない).
void ParticleSystem::SpawnSlash(const DirectX::XMFLOAT3& Center, const DirectX::XMFLOAT3& Normal, float RollRadians,
	float Radius, float Width, const DirectX::XMFLOAT4& Color, float Lifetime)
{
	for (SlashRibbon& ribbon : m_SlashRibbons)
	{
		if (ribbon.IsActive()) { continue; }
		ribbon.Start(Center, Normal, RollRadians, Radius, Width, Color, Lifetime);
		return;
	}
}

bool ParticleSystem::SpawnMovingSlash(const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& Target,
	float Radius, float Width, const DirectX::XMFLOAT4& Color, float Lifetime)
{
	for (SlashRibbon& ribbon : m_SlashRibbons) {
		if (ribbon.IsActive()) { continue; }
		return ribbon.StartMoving(Start, Target, Radius, Width, Color, Lifetime);
	}
	return false;
}

#if _DEBUG
bool ParticleSystem::TryGetMovingSlashDebugSample(size_t Index, DirectX::XMFLOAT3& Center, float& Remaining) const noexcept
{
	if (Index == 0 && m_LegacyDodgeWave.TryGetMotionSample(Center, Remaining)) { return true; }
	if (Index >= m_SlashRibbons.size()) { return false; }
	return m_SlashRibbons[Index].TryGetMotionSample(Center, Remaining);
}
#endif

// 走査を終えてから、返却対象をプールに戻す.
void ParticleSystem::ReleaseQueuedParticles()
{
	for (Particle* p_particle : m_ParticlesToRelease) { m_Pool.Release(p_particle); }
	m_ParticlesToRelease.clear();
}

// パーティクルを再利用し、空きがなければプールに追加する.
void ParticleSystem::Emit(const DirectX::XMFLOAT3& Position, const EmitterParams& Params)
{
	for (int i = 0; i < Params.Count; ++i)
	{
		Particle* p_particle = m_Pool.Acquire();

		// ランダムな球面方向へ放射する(簡易乱数).
		const float angle     = (static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX)) * DirectX::XM_2PI;
		const float elevation = (static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX)) - 0.5f;
		const float speed     = Params.SpeedMin + (static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX)) * (Params.SpeedMax - Params.SpeedMin);
		const float life      = Params.LifeTimeMin + (static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX)) * (Params.LifeTimeMax - Params.LifeTimeMin);

		p_particle->Position     = Position;
		p_particle->Velocity     = { std::cos(angle) * speed, elevation * speed * 2.0f, std::sin(angle) * speed };
		p_particle->Color        = Params.Color;
		p_particle->LifeTime     = life;
		p_particle->MaxLifeTime  = life;
		p_particle->Size         = Params.Size;
		p_particle->GravityScale = Params.GravityScale;
	}
}
