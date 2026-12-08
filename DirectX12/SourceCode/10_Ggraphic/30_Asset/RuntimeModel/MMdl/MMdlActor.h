#pragma once

#include <cfloat>
#include <cmath>
#include <filesystem>
#include <vector>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <memory>

#include <d3d12.h>
#include <DirectXMath.h>

#include "90_Legacy/PMX/PMXStructHeader.h"	// TransformConstantBuffer(b1)を共用する.
#include "30_Asset/Parser/ModelData.h"		// フォーマットを問わないモデルデータ.
#include "MMdlSkeletonData.h"		// ボーン階層・アニメーションクリップ.
#include "10_Ggraphic/30_Asset/RuntimeFormat/RuntimeFormat.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlResource.h"

// 前方宣言.
class DirectX12;
class MmdlRenderer;
class MotionDatabase;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/12.
* @brief     : mmdlランタイム形式をMmdlRendererの既存パイプラインで描画するクラス.
**********************************************************************************/

class MmdlActor final
{
public:
	struct SwordRecoil final
	{
		DirectX::XMFLOAT3 Tip; // 手首座標での刃先.
		float LiftRadians;   // 刃先を持ち上げる角度.
		float TorsoRadians;  // 肩が引かれる方向へ上体をひねる角度.
		DirectX::XMFLOAT3 TorsoTilt;    // ワールド座標の回転軸に角度を掛けた値.
		const std::string* pTorsoBone;  // 上体補正の支点. 未指定なら肩の親を使う.
	};

public:
	/**********************************************************
	* @brief     : ファイル名からモデルを読み込む.
	* @param[in] : FilePath モデルファイルのパス.
	* @param[in] : Renderer 描画に使うモデルレンダラー.
	**********************************************************/
	MmdlActor(const char* FilePath, MmdlRenderer& Renderer);
	/**********************************************************
	* @brief     : パスからモデルを読み込み、リソースを共有する.
	* @param[in] : FilePath モデルファイルのパス.
	* @param[in] : Renderer 描画に使うモデルレンダラー.
	**********************************************************/
	MmdlActor(const std::filesystem::path& FilePath, MmdlRenderer& Renderer);
	/**********************************************************
	* @brief     : 共有リソースからActorを作る.
	* @param[in] : Resource 描画する共有モデルリソース.
	* @param[in] : Renderer 描画に使うモデルレンダラー.
	**********************************************************/
	MmdlActor(std::shared_ptr<MmdlResource> Resource, MmdlRenderer& Renderer);
	~MmdlActor();

	MmdlActor(const MmdlActor&)            = delete;
	MmdlActor& operator=(const MmdlActor&) = delete;
	MmdlActor(MmdlActor&&)                 = delete;
	MmdlActor& operator=(MmdlActor&&)      = delete;

	void Update();
	using PreviewPoseModifier = void (*)(void*, const XSkeleton::SkeletalData&,
		std::vector<DirectX::XMMATRIX>&, std::vector<DirectX::XMMATRIX>&);
#if _DEBUG
	// 編集対象の骨格とモデル座標変換を取得する.
	const XSkeleton::SkeletalData& GetEditorSkeleton() const noexcept { return m_Skeleton; }
	const DirectX::XMMATRIX& GetEditorWorldMatrix() const noexcept { return m_WorldMatrix; }

	// 作成したMCLPをこのプレビューだけに読み込む.
	bool LoadEditorClip(const std::filesystem::path& FilePath);
	void ClearEditorClip() noexcept;
	const XSkeleton::AnimationClip& GetEditorClip() const noexcept { return m_EditorClip; }
	void SetEditorClipTime(float Seconds) noexcept;

	// プレビューの姿勢補正を設定する(クリップ評価後、GPU転送前).
	void SetPreviewPoseModifier(PreviewPoseModifier Modifier, void* pContext) noexcept
	{
		m_PreviewPoseModifier = Modifier;
		m_pPreviewPoseContext = pContext;
	}
#endif
	void Draw();
	// 不透明物を描いた後の残像専用パス.
	void DrawAfterimages();
	void PrepareAfterimages();
	void StartAfterimages(float Duration) noexcept;
	void StartFinisherAfterimages(float Duration) noexcept;
	void SetFinisherAfterimageEmission(bool Enabled) noexcept;
	void ClearAfterimages() noexcept;
#if _DEBUG
	/**********************************************************
	* @brief     : 表示中の残像と現在の描画スロットの転送内容を取得する.
	* @param[in] : Slot           残像セルの番号.
	* @param[out]: Serial         残像の採取順.
	* @param[out]: Position       ワールド座標の残像位置.
	* @param[out]: Alpha          描画バッファの不透明度.
	* @param[out]: CpuPoseHash    CPUが保持するボーン姿勢のハッシュ.
	* @param[out]: UploadPoseHash 描画バッファへ転送したボーン姿勢のハッシュ.
	* @return    : bool 取得できた場合はtrue。失敗時は出力を更新しない.
	**********************************************************/
	bool TryGetAfterimageDebugSample(size_t Slot, unsigned int& Serial, DirectX::XMFLOAT3& Position,
		float& Alpha, std::uint64_t& CpuPoseHash, std::uint64_t& UploadPoseHash) const noexcept;
#endif

	// ワールド行列を設定する(移動・回転・拡縮の反映用).
	// NOTE: 描画後にTransformを戻してはいけない. TransformCBは永続マップされており、
	//       書き込みは即GPUから参照される(戻すと次フレームの描画に一瞬前フレームの行列が残る).
	void SetWorldMatrix(const DirectX::XMMATRIX& World) noexcept;

	/**********************************************************
	* @brief     : 刀身上の点が指定位置へ届くか調べる.
	* @param[in] : Hand      右手ボーン名.
	* @param[in] : BladePoint 刀身上の点(手首座標).
	* @param[in] : Contact   目標位置(ワールド座標).
	* @param[in] : MaxTravel 手首の最大補正距離.
	* @return    : bool 元の腕長と可動量で届くならtrue.
	**********************************************************/
	bool CanAimSwordAt(const std::string& Hand, const DirectX::XMFLOAT3& BladePoint,
		const DirectX::XMFLOAT3& Contact, float MaxTravel) const noexcept;
	/**********************************************************
	* @brief     : 現在フレームの刀身を腕IKで目標位置へ運ぶ.
	* @param[in] : Hand       右手ボーン名.
	* @param[in] : BladePoint 刀身上の点(手首座標).
	* @param[in] : Contact    目標位置(ワールド座標).
	* @param[in] : YawRadians 刀身を横へ回す角度(ラジアン).
	* @param[in] : pRecoil    刃先と上体の反動を指定する場合の補正.
	**********************************************************/
	void AimSwordAt(const std::string& Hand, const DirectX::XMFLOAT3& BladePoint,
		const DirectX::XMFLOAT3& Contact, float YawRadians, const SwordRecoil* pRecoil = nullptr);

	// 現在時刻のクリップ姿勢を再評価する.
	void RefreshBonePose();

	// 不透明度の設定.
	float GetOpacity() const noexcept { return m_Opacity; }
	void SetOpacity(float Opacity) noexcept;

	// 名前でアニメーションクリップを再生する(見つからない場合は何もしない).
	void PlayAnimation(const std::string& ClipName);
	// 次の切替だけ補間時間を指定する. 正数以外は既定値へ戻す.
	void SetNextAnimationBlendDuration(float Seconds) noexcept;
	// 次のクリップ遷移だけに適用する. 負値で無効、0で即時切替.
	void SetNextUpperBodyBlendDuration(float Seconds) noexcept;
	void SetAnimationLooping(bool Loop) noexcept { m_IsAnimationLooping = Loop; }

	// 再生速度倍率の設定. 0は停止、負・非有限は1.0へ戻す.
	float GetPlaybackSpeed() const noexcept { return m_PlaybackSpeed; }
	void SetPlaybackSpeed(float Speed) noexcept { m_PlaybackSpeed = (std::isfinite(Speed) && Speed >= 0.0f) ? Speed : 1.0f; }

	/**********************************************************
	* @brief     : 2つのクリップの補間を設定する.
	* @param[in] : First  補間元のクリップ名.
	* @param[in] : Second 補間先のクリップ名.
	* @param[in] : Weight 補間先の比率。有限値は0～1に収める.
	* @return    : bool 設定できた場合はtrue.
	**********************************************************/
	bool SetAnimationBlend(const std::string& First, const std::string& Second, float Weight);
	bool SetMotionMatchingVelocity(const DirectX::XMFLOAT3& WorldVelocity) noexcept;
	void DisableMotionMatching() noexcept
	{
		if (m_IsMotionMatchingEnabled)
		{
			m_UpperBodyBlendDuration = -1.0f;
#if _DEBUG
			ResetDeadBlendingHistory();
#endif
		}
		m_IsMotionMatchingEnabled = false;
		InvalidateFootMatchedStop();
	}
	bool IsMotionMatchingEnabled() const noexcept { return m_IsMotionMatchingEnabled; }
	// 外部から指定したActionFrameで姿勢を固定する.
	void SetCurrentFrame(float ActionFrame) noexcept
	{
		ClearUpperBodyBlend();
		m_IsMotionMatchingEnabled = false;
#if _DEBUG
		ResetDeadBlendingHistory();
#endif
		InvalidateFootMatchedStop();
		if (m_CurrentClipIndex < 0) { return; }
		m_CurrentTime = ActionFrame / 30.0f * static_cast<float>(m_Skeleton.TicksPerSecond);
		m_IsExternallyDriven = true;
	}

	void StopAnimation() noexcept
	{
		ClearUpperBodyBlend();
		m_CurrentClipIndex = -1;
		m_IsMotionMatchingEnabled = false;
		InvalidateFootMatchedStop();
#if _DEBUG
		ResetDeadBlendingHistory();
#endif
	}
	void SetFootIKEnabled(bool Enabled) noexcept;
	void SetFootMatchedStopEnabled(bool Enabled);
	/**********************************************************
	* @brief     : 補間元と補間先の両方より沈む足先の補正を設定する.
	* @param[in] : Enabled 補正を有効にするか.
	* @param[in] : GroundY ワールド座標の床の高さ。非有限なら補正を無効にする.
	**********************************************************/
	void SetBlendFootClearance(bool Enabled, float GroundY) noexcept;

	// 遷移先の移動tickと再生時計を合わせる.
	void SkipNextAnimationAdvance() noexcept;
	void ClearAnimationCrossFade() noexcept
	{
		ClearUpperBodyBlend();
		m_IsBlending = false;
		InvalidateFootMatchedStop();
#if _DEBUG
		m_IsDeadBlendingActive = false;
#endif
	}
#if _DEBUG
	void DrawFootIKDebug() const;
	bool IsFootIKLocked(int Side) const noexcept;
	float GetFootIKAnchorError(int Side) const noexcept;
	// 右Actorの比較用だけに使う. 既定OFFで通常経路は変えない.
	void SetDeadBlendingEnabled(bool Enabled);
	bool IsDeadBlendingEnabled() const noexcept { return m_IsDeadBlendingEnabled; }
	bool IsAnimationBlending() const noexcept { return m_IsBlending; }
	bool IsDeadBlendingActive() const noexcept { return m_IsDeadBlendingActive; }
	float GetLastMaxLocalAngleChange() const noexcept { return m_LastMaxLocalAngleChange; }
	float GetLastMaxLocalPositionChange() const noexcept { return m_LastMaxLocalPositionChange; }
	// 停止時の支持足比較用. 新規が有効なら選択側、無ければ従来の目標側を返す.
	int GetDebugStopSupportMask() const noexcept;
	// 新規比較の経過秒. 非動作時は-1.
	float GetDebugStopPlacementTime() const noexcept;
#endif

	// バインドポーズでのY軸方向の高さ(Scaleを掛ける前. モデルサイズ検知用).
	float GetLocalHeight() const noexcept { return m_LocalHeight; }

	/**********************************************************
	* @brief     : 現在の姿勢からボーンの位置を取得する.
	* @param[in] : BoneName ボーン名.
	* @param[out]: Out      モデル座標のボーン位置.
	* @return    : bool 取得できた場合はtrue。失敗時は出力を更新しない.
	**********************************************************/
	bool TryGetBoneModelPosition(const std::string& BoneName, DirectX::XMFLOAT3& Out) const;
	/**********************************************************
	* @brief     : 現在のボーン姿勢で点をモデル座標に変換する.
	* @param[in] : BoneName   ボーン名.
	* @param[in] : LocalPoint ボーン座標の点.
	* @param[out]: Out        モデル座標の点.
	* @return    : bool 取得できた場合はtrue。失敗時は出力を更新しない.
	**********************************************************/
	bool TryGetBoneModelPoint(const std::string& BoneName, const DirectX::XMFLOAT3& LocalPoint, DirectX::XMFLOAT3& Out) const;
	/**********************************************************
	* @brief     : 現在のボーン姿勢で線分をモデル座標に変換する.
	* @param[in] : BoneName ボーン名.
	* @param[in] : Start ボーン上の始点.
	* @param[in] : End ボーン上の終点.
	* @param[out]: OutStart モデル座標の始点.
	* @param[out]: OutEnd モデル座標の終点.
	* @return    : bool 両端を取得できた場合はtrue.
	**********************************************************/
	bool TryGetBoneModelSegment(std::string_view BoneName, const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
		DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const noexcept;
	/**********************************************************
	* @brief     : 指定クリップを単独でサンプリングし、線分をモデル座標に変換する.
	* @param[in] : ClipName サンプリングするクリップ名.
	* @param[in] : BoneName 線分が属するボーン名.
	* @param[in] : Seconds  クリップ内の時刻(秒).
	* @param[in] : Start    ボーン座標の始点.
	* @param[in] : End      ボーン座標の終点.
	* @param[out]: OutStart モデル座標の始点.
	* @param[out]: OutEnd   モデル座標の終点.
	* @return    : bool 両端を取得できた場合はtrue。失敗時は出力を更新しない.
	**********************************************************/
	bool TrySampleUnblendedBoneSegment(const std::string& ClipName, const std::string& BoneName, float Seconds,
		const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
		DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const noexcept;
	/**********************************************************
	* @brief     : 再生中のクリップとクロスフェードを使い、線分をモデル座標に変換する.
	* @param[in] : ClipName           現在再生中のクリップ名.
	* @param[in] : BoneName           線分が属するボーン名.
	* @param[in] : Seconds            クリップ内の時刻(秒).
	* @param[in] : BlendOffsetSeconds 現在の補間経過時間に足す時間(秒).
	* @param[in] : Start              ボーン座標の始点.
	* @param[in] : End                ボーン座標の終点.
	* @param[out]: OutStart           モデル座標の始点.
	* @param[out]: OutEnd             モデル座標の終点.
	* @return    : bool 両端を取得できた場合はtrue。補正などで再現できない場合はfalseで出力を更新しない.
	**********************************************************/
	bool TrySampleCrossFadedBoneSegment(const std::string& ClipName, const std::string& BoneName,
		float Seconds, float BlendOffsetSeconds, const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
		DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const noexcept;

	// 読み込み済みのクリップ一覧を参照する.
	const std::vector<XSkeleton::AnimationClip>& GetClips() const noexcept { return m_Skeleton.Clips; }
	int GetCurrentClipIndex() const noexcept { return m_CurrentClipIndex; }
	// 現在のアニメーション内再生位置を秒で取得する(クリップ未再生なら0).
	float GetCurrentAnimationSeconds() const noexcept
	{
		if (m_CurrentClipIndex < 0 || m_Skeleton.TicksPerSecond <= 0) { return 0.0f; }
		return m_CurrentTime / static_cast<float>(m_Skeleton.TicksPerSecond);
	}
	float GetCurrentAnimationDurationSeconds() const noexcept
	{
		if (m_CurrentClipIndex < 0 || m_Skeleton.TicksPerSecond <= 0) { return 0.0f; }
		return static_cast<float>(m_Skeleton.Clips[m_CurrentClipIndex].MaxTime) /
			static_cast<float>(m_Skeleton.TicksPerSecond);
	}

private:
	// ルートパラメータのインデックス(PMXActorと同じシェーダー・ルートシグネチャを使うため揃える).
	enum RootParamIndex
	{
		RP_SCENE_CBV = 0,
		RP_TRANSFORM_CBV,
		RP_MATERIAL_TABLE_CBV_SRV,
		RP_BONE_SRV,
		RP_SHADOW_SRV, // シャドウマップ(ピクセルシェーダーt3. MmdlRendererが管理する共有深度バッファ).
		RP_COUNT
	};

private:
	void DrawInternal(bool AfterimagesOnly);

	/**********************************************************
	* @brief     : リソースを読み込み、Actorの既定値を初期化.
	* @param[in] : Renderer 描画に使うモデルレンダラー.
	* @param[in] : FilePath パスで読み込む場合のファイル。共有リソース経路ではnullptr.
	* @param[in] : Resource 共有リソース。パスで読み込む場合は空.
	**********************************************************/
	MmdlActor(MmdlRenderer& Renderer, const std::filesystem::path* FilePath, std::shared_ptr<MmdlResource> Resource);

	// 読み込み済みモデルから再生と描画の初期状態を作る.
	void InitializeLoadedResource();

	// GPUリソースの作成と初期データ転送を担当.
	void CreateResources();

	// テクスチャがなければレンダラーの白テクスチャを返す.
	MyComPtr<ID3D12Resource> LoadTexture(const std::string& Path);

	// 残像の寿命と発生予約を更新する.
	void UpdateAfterimages() noexcept;

	// FinalMatrixを全ボーン分、指定フレームスロットのBone Bufferへ書き込む.
	void UpdateBoneMatrices(UINT FrameSlot, PreviewPoseModifier Modifier = nullptr, void* pContext = nullptr);
	void InitializeMotionMatching();
	void UpdateMotionMatching();

	// 走りから待機へ切り替える前に、支持脚と踏み替えの状態を準備する.
	void PrepareFootMatchedStopBlend(const std::string& ClipName);

	/**********************************************************
	* @brief     : 接地目標に合わせて足の姿勢を補正する.
	* @param[in,out]: Locals 各ボーンのローカル変換.
	* @param[in,out]: Worlds 階層を反映した各ボーンのモデル座標変換.
	**********************************************************/
	void ApplyFootIK(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds);

	// 現在のボーンからモデルへの変換を参照する.
	const DirectX::XMFLOAT4X4* FindBoneModelTransform(std::string_view BoneName) const noexcept;

private:
	MmdlRenderer& m_Renderer;
	DirectX12&   m_Dx12;
	std::shared_ptr<MmdlResource> m_spResource;

	MyComPtr<ID3D12Resource> m_cpVertexBuffer;
	D3D12_VERTEX_BUFFER_VIEW m_VertexBufferView;

	MyComPtr<ID3D12Resource> m_cpIndexBuffer;
	D3D12_INDEX_BUFFER_VIEW  m_IndexBufferView;

	// TransformCB(b1)・Bone StructuredBuffer(t3)はCPUがUpdate()中に直接上書きし、GPUはDraw()で
	// 即参照する常時マップ済みバッファのため、DirectX12::FrameBufferCount分持って
	// CPU/GPUのフレームパイプライニング競合(前フレームの描画がまだ読んでいる最中に
	// 次フレームの値で上書きしてしまう)を避ける. 値はDirectX12::FrameBufferCountと合わせること
	// (他クラスもSpriteRenderer等と同様、シンボルではなく直値2で持つのがこのプロジェクトの慣例).
	static constexpr UINT FRAME_BUFFER_COUNT = 2;
	static constexpr UINT SCENE_DESCRIPTOR_COUNT = FRAME_BUFFER_COUNT * 2;
	static constexpr UINT MATERIAL_DESCRIPTOR_COUNT = 4;   // 材質CBVと3種類のテクスチャSRV.
	static constexpr UINT AFTERIMAGE_DESCRIPTOR_COUNT = 2; // 残像の変換CBVとボーンSRV.
	static constexpr UINT AFTERIMAGE_COUNT = 12;
	static constexpr UINT JUST_DODGE_AFTERIMAGE_COUNT = 4;
	struct AfterimageCell
	{
		DirectX::XMMATRIX World;             // 採取時のワールド行列.
		float             Remaining;         // 残り表示時間(秒).
		unsigned int      Serial;            // 残像の採取順.
		std::vector<DirectX::XMMATRIX> Palette; // 採取時のボーン行列.

		MyComPtr<ID3D12Resource> TransformBuffer[FRAME_BUFFER_COUNT];
		MyComPtr<ID3D12Resource> BoneBuffer[FRAME_BUFFER_COUNT];

		// バッファを所有する配列と同じフレーム番号で参照する.
		PMX::TransformConstantBuffer* MappedTransform[FRAME_BUFFER_COUNT];
		DirectX::XMMATRIX*            MappedBones[FRAME_BUFFER_COUNT];

		AfterimageCell() noexcept
			: World           { DirectX::XMMatrixIdentity() }
			, Remaining       { 0.0f }
			, Serial          { 0 }
			, Palette         {}
			, TransformBuffer {}
			, BoneBuffer      {}
			, MappedTransform {}
			, MappedBones     {}
		{}
	};
	std::array<AfterimageCell, AFTERIMAGE_COUNT> m_Afterimages;
	std::vector<DirectX::XMMATRIX> m_AfterimageCurrentPalette;
	bool m_IsAfterimagePreparationAttempted;
	bool m_IsAfterimagePrepared;
	bool m_IsAfterimagePending;
	bool m_IsFinisherAfterimage;
	bool m_IsFinisherAfterimageEmissionEnabled;
	float m_AfterimageEmitterRemaining;
	float m_AfterimageSpawnElapsed;
	float m_AfterimageUpdateDelta;
	UINT m_AfterimageNextCell;
	UINT m_AfterimageDescriptorBase;
	unsigned int m_AfterimageSerial;

#if _DEBUG
	XSkeleton::AnimationClip m_EditorClip;     // 共有骨格と別に保持する制作クリップ.
	PreviewPoseModifier m_PreviewPoseModifier; // プレビューの姿勢補正.
	void* m_pPreviewPoseContext;               // 補正対象の非所有参照.
#endif
	DirectX::XMMATRIX             m_WorldMatrix; // 最後にSetWorldMatrix()された値(毎フレーム今回のスロットへ書き戻す).
	float m_Opacity;
	MyComPtr<ID3D12Resource>      m_cpTransformConstantBuffers[FRAME_BUFFER_COUNT];
	PMX::TransformConstantBuffer* m_pMappedTransformCB[FRAME_BUFFER_COUNT];

	MyComPtr<ID3D12Resource>  m_cpBoneTransformBuffers[FRAME_BUFFER_COUNT]; // StructuredBuffer<float4x4>(t3). ボーン数ぶん.
	DirectX::XMMATRIX*        m_pMappedBoneTransforms[FRAME_BUFFER_COUNT];

	MyComPtr<ID3D12DescriptorHeap> m_cpCbvSrvUavHeap;
	UINT m_CbvSrvUavDescriptorSize;

	Model::ModelData               m_ModelData;
	XSkeleton::SkeletalData        m_OwnedSkeleton;
	const XSkeleton::SkeletalData& m_Skeleton;

	// ボーン姿勢の計算中に使うCPU作業領域.
	std::vector<const XSkeleton::BoneAnimation*> m_AnimationByBone;   // 再生クリップの索引.
	std::vector<const XSkeleton::BoneAnimation*> m_BlendFirstByBone;  // ブレンド元クリップの索引.
	std::vector<const XSkeleton::BoneAnimation*> m_BlendSecondByBone; // ブレンド先クリップの索引.
	std::vector<DirectX::XMMATRIX> m_PoseWorldTransforms; // 階層を反映したモデル座標の行列.

	float m_LocalHeight; // バインドポーズでの高さ(Y方向 max-min. モデルサイズ検知用).

	std::vector<MyComPtr<ID3D12Resource>> m_TextureResources; // ベーステクスチャ(MaterialIndexに対応).
	std::vector<DirectX::XMFLOAT3>       m_BoneModelPositions; // モデル座標のボーン位置.
	std::vector<DirectX::XMFLOAT4X4> m_BoneModelTransforms;
	std::vector<MyComPtr<ID3D12Resource>> m_ToonResources; // トゥーンテクスチャ(MaterialIndexに対応).
	std::vector<MyComPtr<ID3D12Resource>> m_SphereResources; // スフィアテクスチャ(MaterialIndexに対応).
	std::vector<RuntimeFormat::SkinSubmeshRole> m_SkinSubmeshRoles; // モデル固有の合成役割.
	float m_FrontCompositeOpacity; // オフスクリーン結果の不透明度.
	float m_FrontCompositeMaxDistance; // 髪を奥へ緩和する距離.

	int   m_CurrentClipIndex; // 再生中のクリップ(m_Skeleton.Clipsへのインデックス. -1=未再生=バインドポーズ).
	bool m_IsAnimationLooping;
	int m_AnimationBlendFirst;
	int m_AnimationBlendSecond;
	float m_AnimationBlendWeight;
	float m_CurrentTime; // 現在のクリップ内再生時刻(ファイル依存の時間軸. 秒ではない).
	bool  m_IsExternallyDriven; // 外部指定フレームで再生を停止中.
	float m_PlaybackSpeed; // 再生速度倍率(コンボフロー用. 1.0=等速).
	bool  m_IsAnimationAdvanceSkipped;
	struct FootIKState
	{
		int               Upper;
		int               Lower;
		int               Ankle;
		int               Toe;
		bool              Locked;
		bool              HasPrevious;
		bool              HasAnchor;
		bool              CanRelock;
		float             PreviousToeY;
		float             MinToeHeight;
		float             Weight;
		DirectX::XMFLOAT3 Anchor;
		DirectX::XMFLOAT3 AnimatedToe;
		DirectX::XMFLOAT3 CorrectedToe;

		FootIKState() noexcept
			: Upper        { -1 }
			, Lower        { -1 }
			, Ankle        { -1 }
			, Toe          { -1 }
			, Locked       { false }
			, HasPrevious  { false }
			, HasAnchor    { false }
			, CanRelock    { true }
			, PreviousToeY { 0.0f }
			, MinToeHeight { FLT_MAX }
			, Weight       { 0.0f }
			, Anchor       {}
			, AnimatedToe  {}
			, CorrectedToe {}
		{}
	};
	FootIKState m_FootIK[2];
	bool m_IsFootIKEnabled;
	bool m_IsFootIKInitialized;
	// 接地推定付き停止ブレンド用(Playerだけopt-in. 実コリジョン接地ではない).
	bool m_IsFootMatchedStopEnabled;
	bool m_IsFootStopResolved;
	bool m_IsFootStopValid;
	int m_FootStopToe[2];
	float m_FootStopBindY[2];
	float m_FootStopToeY[2];
	float m_FootStopVelocity[2];
	bool m_IsFootStopPreviousSampleAvailable[2];
	bool m_IsFootStopVelocityAvailable[2];
	bool m_IsFootStopActive;
	bool m_IsFootStopTarget[2];
	std::vector<char> m_FootStopMask;
	void InvalidateFootMatchedStop() noexcept;
	void DiscardFootMatchedStopBlend() noexcept;
	// 足先クリアランス補正(Playerだけopt-in. 停止ブレンドとは独立).
	struct BlendFootClearanceLeg
	{
		int Upper;
		int Lower;
		int Ankle;
		int Toe;

		BlendFootClearanceLeg() noexcept
			: Upper { -1 }
			, Lower { -1 }
			, Ankle { -1 }
			, Toe   { -1 }
		{}
	};
	BlendFootClearanceLeg m_BlendFootClearanceLeg[2];
	bool  m_IsBlendFootClearanceEnabled;
	float m_BlendFootClearanceGroundY;
	bool  m_IsBlendFootClearanceValid;
	std::vector<DirectX::XMMATRIX> m_BlendFootClearanceSource;
	std::vector<DirectX::XMMATRIX> m_BlendFootClearanceTarget;
	void ResolveBlendFootClearance();
	/**********************************************************
	* @brief     : 補間で沈んだ足先を補正する.
	* @param[in,out]: Locals 各ボーンのローカル変換.
	* @param[in,out]: Worlds 階層を反映した各ボーンのモデル座標変換.
	**********************************************************/
	void ApplyBlendFootClearance(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds);
	const MotionDatabase* m_pMotionDatabase;
	std::shared_ptr<const MotionDatabase> m_spMotionDatabase;
	std::vector<int> m_MotionClips;
	std::vector<const XSkeleton::BoneAnimation*> m_UpperBodyAnimations;
	std::array<int, 3> m_MotionJoints;
	std::array<DirectX::XMFLOAT3, 3> m_MotionPose;
	std::array<DirectX::XMFLOAT3, 3> m_PreviousMotionPose;
	DirectX::XMFLOAT3 m_MotionWorldVelocity;
	DirectX::XMFLOAT3 m_LastSearchVelocity;
	int m_MotionClip;
	int m_UpperBodyClip;
	float m_MotionSearchElapsed;
	bool m_IsMotionMatchingEnabled;
	bool m_IsMotionPoseAvailable;
	bool m_IsMotionVelocityAvailable;

	// クロスフェード用(PlayAnimation切替時に前ポーズへ線形補間で滑らかにつなぐ).
	static constexpr float BLEND_DURATION = 0.2f;                       // ブレンド時間(秒).
	std::vector<DirectX::XMMATRIX> m_BlendSourceLocals;                 // ブレンド開始時の各ボーンのローカル変換.
	std::vector<DirectX::XMMATRIX> m_LastLocalTransforms;               // 前フレームの各ボーンのローカル変換(スナップショット取得用).
	bool  m_IsBlending;                                       // ブレンド中か.
	float m_BlendElapsed;                                        // ブレンド経過時間(秒).
	float m_BlendDuration;
	float m_NextAnimationBlendDuration;
	float m_NextUpperBodyBlendDuration;
	float m_UpperBodyBlendDuration;
	std::vector<unsigned char> m_UpperBodyBlendMask;
	bool m_IsUpperBodyBlendMaskResolved;
	bool m_IsUpperBodyBlendMaskValid;
	bool ResolveUpperBodyBlendMask();
	void ClearUpperBodyBlend() noexcept
	{
		m_NextUpperBodyBlendDuration = m_UpperBodyBlendDuration = -1.0f;
	}
	// アイドル→走り開始の足先だけを比較する.
	bool m_IsRunEntryEffectorCompare;
#if _DEBUG
	// 比較用の速度は半減期で減衰させる(短くすると外挿がすぐ消える).
	static constexpr float DEAD_BLEND_HALF_LIFE = 0.05f;                   // 速度半減期(秒).
	bool m_IsDeadBlendingEnabled;                                 // 右Actorの比較用フラグ.
	bool m_IsDeadBlendDiagnosticsEnabled;
	bool m_IsDeadBlendingActive;                                  // 減衰外挿で混ぜている最中か.
	bool m_IsDeadBlendPreviousPoseAvailable;                                     // 速度計算用の前回出力があるか.
	bool m_IsDeadBlendVelocityAvailable;                                     // 速度が有効か.
	int m_DeadVelocityClip;                                        // 速度を測ったクリップ.
	std::vector<DirectX::XMMATRIX> m_DeadPreviousLocals;                // 前回出力(速度計算用).
	std::vector<DirectX::XMFLOAT3> m_DeadLinearVelocities;              // 各ボーンの並進速度.
	std::vector<DirectX::XMFLOAT3> m_DeadAngularVelocities;             // 各ボーンの角速度(軸*rad/s).
	std::vector<DirectX::XMMATRIX> m_DeadSourceLocals;                 // 切替時の出力姿勢.
	std::vector<DirectX::XMFLOAT3> m_DeadSourceLinear;                 // 切替時の並進速度.
	std::vector<DirectX::XMFLOAT3> m_DeadSourceAngular;                // 切替時の角速度.
	float m_LastMaxLocalAngleChange;                             // 前回出力からの最大角変化(rad).
	float m_LastMaxLocalPositionChange;                          // 前回出力からの最大位置変化.
	void EnsureDeadBlendingCapacity();
	void ResetDeadBlendingHistory() noexcept;
#endif
	// 停止ブレンドとは別に、踏み替えが終わるまで保持する.
	static constexpr float STOP_PLANT_HOLD_TIME = 1.0f / 15.0f;
	static constexpr float STOP_PLANT_STEP_TIME = 1.0f / 5.0f;
	static constexpr float STOP_PLANT_TOTAL_TIME = STOP_PLANT_HOLD_TIME + STOP_PLANT_STEP_TIME;
	bool m_IsStopPlantActive;
	int m_StopPlantSide;
	float m_StopPlantElapsed;
	DirectX::XMFLOAT3 m_StopPlantAnchor;
	DirectX::XMFLOAT3 m_StopPlantLanding;
	bool m_IsStopPlantLandingAvailable;
	int m_StopPlantUpper[2];
	int m_StopPlantLower[2];
	int m_StopPlantAnkle[2];
	void ClearStopPlantCompare() noexcept;
	/**********************************************************
	* @brief     : 停止時の支持足と踏み替えの姿勢を補正する.
	* @param[in,out]: Locals 各ボーンのローカル変換.
	* @param[in,out]: Worlds 階層を反映した各ボーンのモデル座標変換.
	**********************************************************/
	void ApplyStopPlantCompare(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds);
	// 旋回中の接地ずれを抑える.
	struct TurnPlantLeg
	{
		bool              Holding;
		bool              Releasing;
		DirectX::XMFLOAT3 AnchorWorld;
		DirectX::XMFLOAT3 HoldOffset;
		DirectX::XMFLOAT3 ReleaseStart;
		float             ReleaseElapsed;

		TurnPlantLeg() noexcept
			: Holding        { false }
			, Releasing      { false }
			, AnchorWorld    {}
			, HoldOffset     {}
			, ReleaseStart   {}
			, ReleaseElapsed { 0.0f }
		{}
	};
	void ClearTurnPlantCompare() noexcept;
	/**********************************************************
	* @brief     : 旋回中の接地ずれを抑える.
	* @param[in,out]: Locals 各ボーンのローカル変換.
	* @param[in,out]: Worlds 階層を反映した各ボーンのモデル座標変換.
	**********************************************************/
	void ApplyTurnPlantCompare(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds);
	int m_TurnPlantUpper[2];
	int m_TurnPlantLower[2];
	int m_TurnPlantAnkle[2];
	int m_TurnPlantToe[2];
	bool m_IsTurnPlantResolved;
	bool m_IsTurnPlantValid;
	bool m_IsTurnPlantPreviousSampleAvailable;
	int m_TurnPlantPrevClip;
	float m_TurnPlantPrevYaw;
	float m_TurnPlantPrevSec;
	DirectX::XMFLOAT3 m_TurnPlantPrevRawToe[2];
	TurnPlantLeg m_TurnPlantLeg[2];
	// 停止アイドルの靴底クリアランス比較. 実際に描かれる靴の頂点だけを測る.
	static constexpr float STOP_SOLE_CLEARANCE_MARGIN = 0.0001f;
	bool m_IsStopSoleCompareValid;
	int m_StopSoleUpper[2];
	int m_StopSoleLower[2];
	int m_StopSoleAnkle[2];
	int m_StopSoleToe[2];
	std::vector<int> m_StopSoleVertices[2];
	std::vector<DirectX::XMMATRIX> m_StopSolePalette;
	void InitializeStopSoleCompare();
	/**********************************************************
	* @brief     : スキニングした靴底の最低位置を測る.
	* @param[in] : Side      足の番号(0か1).
	* @param[in] : Worlds    階層を反映した各ボーンのモデル座標変換.
	* @param[out]: OutWorldY ワールド座標の最低Y。計測できなければ0.
	* @return    : bool 計測できた場合はtrue.
	**********************************************************/
	bool MeasureStopSoleHeight(int Side, const std::vector<DirectX::XMMATRIX>& Worlds, float& OutWorldY);
	/**********************************************************
	* @brief     : 停止アイドルの靴底の高さを補正する.
	* @param[in,out]: Locals 各ボーンのローカル変換.
	* @param[in,out]: Worlds 階層を反映した各ボーンのモデル座標変換.
	**********************************************************/
	void ApplyStopSoleCompare(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds);
	bool m_IsIdleFootPlantArmed;
	bool m_IsIdleFootPlantWorldAvailable;
	bool m_IsIdleFootPlantAnchored[2];
	DirectX::XMFLOAT3 m_IdleFootPlantAnchor[2];
	DirectX::XMMATRIX m_IdleFootPlantActorWorld;
	void ClearIdleFootPlant() noexcept;
	/**********************************************************
	* @brief     : 待機姿勢の足を接地位置に保つ.
	* @param[in,out]: Locals 各ボーンのローカル変換.
	* @param[in,out]: Worlds 階層を反映した各ボーンのモデル座標変換.
	**********************************************************/
	void ApplyIdleFootPlant(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds);
	// 接地候補が無い停止で、支持足を残したまま二足を順に踏み替える比較.
	static constexpr float UNPLANTED_STOP_STEP_TIME = STOP_PLANT_STEP_TIME;
	static constexpr float UNPLANTED_STOP_TOTAL_TIME = 2.0f * UNPLANTED_STOP_STEP_TIME;
	struct UnplantedStopLeg
	{
		DirectX::XMMATRIX StartAnkleModel;
		DirectX::XMMATRIX EndAnkleModel;
		DirectX::XMFLOAT3 StartAnkleWorld;
		DirectX::XMFLOAT3 EndAnkleWorld;
		DirectX::XMFLOAT4 StartAnkleRotation;
		DirectX::XMFLOAT4 EndAnkleRotation;
		DirectX::XMMATRIX StartToeLocal;
		DirectX::XMMATRIX EndToeLocal;

		UnplantedStopLeg() noexcept
			: StartAnkleModel    { DirectX::XMMatrixIdentity() }
			, EndAnkleModel      { DirectX::XMMatrixIdentity() }
			, StartAnkleWorld    {}
			, EndAnkleWorld      {}
			, StartAnkleRotation {}
			, EndAnkleRotation   {}
			, StartToeLocal      { DirectX::XMMatrixIdentity() }
			, EndToeLocal        { DirectX::XMMatrixIdentity() }
		{}
	};
	bool m_IsUnplantedStopPending;
	bool m_IsUnplantedStopActive;
	float m_UnplantedStopElapsed;
	int m_UnplantedStopSupportSide;
	DirectX::XMMATRIX m_UnplantedStopActorWorld;
	UnplantedStopLeg m_UnplantedStopLeg[2];
	std::vector<DirectX::XMMATRIX> m_UnplantedStopSourceWorlds;
	std::vector<DirectX::XMMATRIX> m_UnplantedStopTargetLocals;
	std::vector<DirectX::XMMATRIX> m_UnplantedStopTargetWorlds;
	void ClearUnplantedStopCompare() noexcept;
	/**********************************************************
	* @brief     : 停止時の踏み替えに使う開始姿勢と目標姿勢を用意する.
	* @param[in] : Locals 現在の各ボーンのローカル変換.
	* @param[in] : Worlds 階層を反映した各ボーンのモデル座標変換.
	* @return    : bool 踏み替えの準備ができた場合はtrue.
	**********************************************************/
	bool InitializeUnplantedStopCompare(const std::vector<DirectX::XMMATRIX>& Locals, const std::vector<DirectX::XMMATRIX>& Worlds);
	/**********************************************************
	* @brief     : 停止時に支持足を残し、左右の踏み替えを順に適用する.
	* @param[in,out]: Locals 各ボーンのローカル変換.
	* @param[in,out]: Worlds 階層を反映した各ボーンのモデル座標変換.
	**********************************************************/
	void ApplyUnplantedStopCompare(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds);

};
