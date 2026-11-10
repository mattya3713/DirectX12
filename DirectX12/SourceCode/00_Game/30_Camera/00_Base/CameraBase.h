#pragma once

#include <memory>
#include <DirectXMath.h>

struct Transform;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/06.
* @brief     : カメラの基底クラス.
**********************************************************************************/

class CameraBase
{
public:
	CameraBase();
	virtual ~CameraBase();

	CameraBase(const CameraBase&)            = delete;
	CameraBase& operator=(const CameraBase&) = delete;
	CameraBase(CameraBase&&)                 = delete;
	CameraBase& operator=(CameraBase&&)      = delete;

	// 毎フレーム更新(派生クラスで実装).
	virtual void Update() = 0;

	// アクティブカメラに選ばれた際の処理(派生クラスで必要なら実装).
	virtual void OnActivated() {}
	// アクティブカメラから外された際の処理(派生クラスで必要なら実装).
	virtual void OnDeactivated() {}

	// ビュー・プロジェクション行列の更新.
	void UpdateViewProjection();

public: // Getter・Setter.

	// 視点の設定.
	const DirectX::XMFLOAT3& GetPosition() const noexcept;
	void SetPosition(const DirectX::XMFLOAT3& Position) noexcept;

	// 注視点の設定.
	const DirectX::XMFLOAT3& GetLook() const noexcept;
	void SetLook(const DirectX::XMFLOAT3& Look) noexcept;

	// ビュー行列の取得.
	const DirectX::XMMATRIX& GetViewMatrix() const noexcept;
	// プロジェクション行列の取得.
	const DirectX::XMMATRIX& GetProjMatrix() const noexcept;
	// ビュー・プロジェクション合成行列の取得.
	DirectX::XMMATRIX GetViewProjMatrix() const noexcept;

	// 前方向ベクトルの取得.
	DirectX::XMFLOAT3 GetForward() const noexcept;
	// 右方向ベクトルの取得.
	DirectX::XMFLOAT3 GetRight() const noexcept;
	/**********************************************************
	* @brief      : 回転角から前方向と右方向を求める.
	* @param[out] : Forward 前方向の出力先.
	* @param[out] : Right   右方向の出力先.
	**********************************************************/
	void GetBasis(DirectX::XMFLOAT3& Forward, DirectX::XMFLOAT3& Right) const noexcept;

	/**********************************************************
	* @brief      : 揺れを含まない移動方向を求める. 方向を作れない場合は両方ともゼロにする.
	* @param[out] : Forward 前方向の出力先.
	* @param[out] : Right   右方向の出力先.
	**********************************************************/
	void GetMovementBasis(DirectX::XMFLOAT3& Forward, DirectX::XMFLOAT3& Right) const noexcept;

	// Yawの設定(ラジアン).
	float GetYaw() const noexcept;
	void SetYaw(float Yaw) noexcept;

	// Pitchの設定(ラジアン).
	float GetPitch() const noexcept;
	void SetPitch(float Pitch) noexcept;

	// 垂直画角の設定(ラジアン).
	float GetFovY() const noexcept;
	void SetFovY(float FovY) noexcept;

	// アスペクト比の設定.
	void SetAspect(float Aspect) noexcept;

	/**********************************************************
	* @brief     : カメラの揺れを開始する. 既存の揺れは上書きする.
	* @param[in] : Intensity 揺れ幅.
	* @param[in] : Duration  持続時間(秒).
	**********************************************************/
	void Shake(float Intensity, float Duration) noexcept;
	/**********************************************************
	* @brief     : 他の乱数処理と独立した揺れを開始する.
	* @param[in] : Intensity 揺れ幅.
	* @param[in] : Duration  持続時間(秒).
	**********************************************************/
	void ShakeIndependent(float Intensity, float Duration) noexcept;

protected:

	// ビュー(カメラ)変換の更新.
	void ViewUpdate();
	// プロジェクション(射影)変換の更新.
	void ProjectionUpdate();

protected:
	std::unique_ptr<Transform> m_upTransform;	// カメラの位置・回転(RotationはX:Pitch, Y:Yawとして使用).
	DirectX::XMFLOAT3          m_LookPos;		// 注視点.

	DirectX::XMMATRIX m_View;	// ビュー行列.
	DirectX::XMMATRIX m_Proj;	// プロジェクション行列.

	float m_FovY;		// 垂直画角(ラジアン).
	float m_Aspect;		// アスペクト比.
	float m_NearClip;	// ニアクリップ.
	float m_FarClip;	// ファークリップ.

private:
	// 画面揺れを更新し、オフセットを返す.
	DirectX::XMFLOAT3 UpdateShake() noexcept;

private:
	float m_ShakeIntensity;	// 揺れ幅(開始時の最大値).
	float m_ShakeDuration;	// 持続時間(秒).
	float m_ShakeElapsed;	// 経過時間(秒).
	bool m_IsShakeIndependent; // 画面揺れに独立した乱数を使う.
};
