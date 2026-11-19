#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "00_Game/10_Object/00_Base/GameObject.h"
#include "10_Ggraphic/30_Asset/Parser/IMesh.h"

class MmdlActor;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : メッシュを保持するゲームオブジェクトの基底クラス.
**********************************************************************************/

class MeshObject : public GameObject
{
public:
	MeshObject();
	~MeshObject() override = default;

	void Update() override;
	void Draw() override;

public:
	// 予約中の再生設定を適用してからメッシュを接続する.
	void AttachMesh(std::shared_ptr<IMesh> pMesh);

	// 未接続でもクリップ名を保存し、接続時に再生する.
	void PlayNamedClip(const std::string& ClipName);

	// 接続中のモデルにクリップがあるか.
	bool HasNamedClip(const std::string& ClipName) const noexcept;

	/**********************************************************
	* @brief     : 移動速度を設定してモーション検索を有効にする.
	* @param[in] : WorldVelocity ワールド座標の速度(XZ成分).
	* @return    : 設定できた場合はtrue.
	**********************************************************/
	// Actorがある場合、失敗時も上半身の補間は解除される.
	bool SetMotionMatchingVelocity(const DirectX::XMFLOAT3& WorldVelocity);

	// アタッチ中のメッシュへActionFrameを直接指定する.
	void SetCurrentFrame(float ActionFrame);

	// 接地推定付き停止ブレンドのopt-in(未接続でも保存しAttachMeshで引き継ぐ).
	void SetFootMatchedStopEnabled(bool Enabled);

	/**********************************************************
	* @brief     : 足先クリアランス補正を設定する.
	* @param[in] : Enabled   補正を有効にするか.
	* @param[in] : GroundY   床の高さ.
	**********************************************************/
	void SetBlendFootClearance(bool Enabled, float GroundY);

	// 遷移先の移動tickと再生時計を合わせる.
	void SkipNextAnimationAdvance() noexcept;
	void SetNextUpperBodyBlendDuration(float Seconds) noexcept;
	void SetNextAnimationBlendDuration(float Seconds) noexcept;
	void ClearAnimationCrossFade() noexcept;

	// アニメーション再生位置の設定.
	float GetCurrentAnimationSeconds() const { return m_spMesh ? m_spMesh->GetCurrentAnimationSeconds() : 0.0f; }

	// アニメーション再生時間の設定(未対応・未再生は0).
	float GetCurrentAnimationDurationSeconds() const noexcept;

	// アニメーション再生速度の設定.
	float GetAnimPlaybackSpeed() const noexcept { return m_AnimationSpeed; }
	void SetAnimPlaybackSpeed(float Speed) { m_AnimationSpeed = Speed; if (m_spMesh) { m_spMesh->SetPlaybackSpeed(Speed); } }

	// アニメーションのループ設定.
	void SetAnimationLooping(bool Loop) { m_IsAnimationLooping = Loop; if (m_spMesh) { m_spMesh->SetAnimationLooping(Loop); } }
	/**********************************************************
	* @brief     : ２つのアニメーションの合成を設定する.
	* @param[in] : First    １つ目のクリップ名.
	* @param[in] : Second   ２つ目のクリップ名.
	* @param[in] : Weight   ２つ目のクリップの重み.
	* @return    : bool     設定できた場合はtrue.
	**********************************************************/
	bool SetAnimationBlend(const std::string& First, const std::string& Second, float Weight) { return m_spMesh && m_spMesh->SetAnimationBlend(First, Second, Weight); }

	/**********************************************************
	* @brief     : ボーンのワールド位置を取得する.
	* @param[in] : BoneName   ボーン名.
	* @param[out]: Out        取得した位置.
	* @return    : bool       取得できた場合はtrue.
	**********************************************************/
	bool TryGetBoneWorldPosition(const std::string& BoneName, DirectX::XMFLOAT3& Out) const;
	/**********************************************************
	* @brief     : ボーン上の点をワールド座標へ変換する.
	* @param[in] : BoneName     ボーン名.
	* @param[in] : LocalPoint   ボーン上の点.
	* @param[out]: Out          変換した位置.
	* @return    : bool         取得できた場合はtrue.
	**********************************************************/
	bool TryGetBoneWorldPoint(const std::string& BoneName, const DirectX::XMFLOAT3& LocalPoint, DirectX::XMFLOAT3& Out) const;
	/**********************************************************
	* @brief     : 指定クリップのボーン上の線分を取得する.
	* @param[in] : ClipName    クリップ名.
	* @param[in] : BoneName    ボーン名.
	* @param[in] : Seconds     クリップ内の時刻(秒).
	* @param[in] : OwnerPose   オブジェクトの姿勢.
	* @param[in] : Start       ボーン上の線分の始点.
	* @param[in] : End         ボーン上の線分の終点.
	* @param[out]: OutStart    ワールド座標での始点.
	* @param[out]: OutEnd      ワールド座標での終点.
	* @return    : bool        取得できた場合はtrue.
	**********************************************************/
	bool TrySampleUnblendedBoneWorldSegment(const std::string& ClipName, const std::string& BoneName, float Seconds,
		const Transform& OwnerPose, const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
		DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const;
	/**********************************************************
	* @brief     : クロスフェード中のボーン上の線分を取得する.
	* @param[in] : ClipName             再生中のクリップ名.
	* @param[in] : BoneName             ボーン名.
	* @param[in] : Seconds              クリップ内の時刻(秒).
	* @param[in] : BlendOffsetSeconds   クロスフェードの経過時間(秒).
	* @param[in] : OwnerPose            オブジェクトの姿勢.
	* @param[in] : Start                ボーン上の線分の始点.
	* @param[in] : End                  ボーン上の線分の終点.
	* @param[out]: OutStart             ワールド座標での始点.
	* @param[out]: OutEnd               ワールド座標での終点.
	* @return    : bool                 取得できた場合はtrue.
	**********************************************************/
	bool TrySampleCrossFadedBoneWorldSegment(const std::string& ClipName, const std::string& BoneName,
		float Seconds, float BlendOffsetSeconds, const Transform& OwnerPose,
		const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
		DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const;

	// モデルの高さの設定.
	float GetLocalHeight() const { return m_spMesh ? m_spMesh->GetLocalHeight() : 0.0f; }
#if _DEBUG
	/**********************************************************
	* @brief     : ボーンのワールド位置を取得する.
	* @param[in] : BoneName   ボーン名.
	* @param[out]: Out        取得した位置.
	* @return    : bool       取得できた場合はtrue.
	**********************************************************/
	bool TryGetDebugBoneWorldPosition(const std::string& BoneName, DirectX::XMFLOAT3& Out) const { return TryGetBoneWorldPosition(BoneName, Out); }
	// 停止時の支持足の設定(計測用).
	int GetDebugStopSupportMask() const noexcept;
	// 停止時の接地時刻の設定(計測用).
	float GetDebugStopPlacementTime() const noexcept;
	// 比較開始時だけ待機クリップを先頭へ戻す(未知クリップは何も変えずfalse).
	bool ResetDebugAnimationStart(const std::string& ClipName);
#endif

protected:
	// メッシュがあれば描画姿勢を同期する. 再生時刻は進めない.
	bool TrySyncMeshWorldTransform();
	// 接続中のメッシュを参照する. 差し替え後へ持ち越さない.
	IMesh* GetAttachedMesh() const noexcept { return m_spMesh.get(); }
	// アタッチ中のActorへの非所有参照. メッシュ差し替え後へ持ち越さない.
	MmdlActor* GetMmdlActor() const noexcept;
	virtual Transform GetMeshWorldTransform() const { return GetTransform(); }
	/**********************************************************
	* @brief     : 現在のボーン姿勢で線分をワールド座標に変換する.
	* @param[in] : BoneName ボーン名.
	* @param[in] : Start ボーン上の始点.
	* @param[in] : End ボーン上の終点.
	* @param[out]: OutStart ワールド座標の始点.
	* @param[out]: OutEnd ワールド座標の終点.
	* @return    : bool 両端を取得できた場合はtrue.
	**********************************************************/
	bool TryGetBoneWorldSegment(std::string_view BoneName, const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
		DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const;

private:
	/**********************************************************
	* @brief     : ボーン上の線分を指定した姿勢のワールド座標へ変換する.
	* @param[in] : OwnerPose   変換先のオブジェクトの姿勢.
	* @param[in] : Start       線分の始点.
	* @param[in] : End         線分の終点.
	* @param[out]: OutStart    変換後の始点.
	* @param[out]: OutEnd      変換後の終点.
	* @return    : bool       変換できた場合はtrue.
	**********************************************************/
	bool TryTransformBoneSegment(const Transform& OwnerPose, const DirectX::XMFLOAT3& Start,
		const DirectX::XMFLOAT3& End, DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const;

private:
	std::shared_ptr<IMesh> m_spMesh; // アタッチ中のメッシュ.

	// 非同期ロード前に入ったStateの再生要求を保持する.
	std::string m_AnimationClip; // 予約中のクリップ名.
	float m_AnimationSpeed;      // 再生速度の倍率.
	bool m_IsAnimationLooping;         // 再生を繰り返すか.
	bool m_IsFootMatchedStopEnabled;   // 接地に合わせた停止補間を使うか.
};
