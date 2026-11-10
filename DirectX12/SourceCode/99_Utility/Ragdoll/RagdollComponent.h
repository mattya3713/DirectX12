#pragma once

#include <DirectXMath.h>
#include <cstdint>
#include <vector>

class RagdollDefinition;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : ラグドールの状態と物理姿勢を管理する.
**********************************************************************************/
class RagdollComponent final
{
public:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : 一つのボディの位置と速度.
	**********************************************************************************/
	struct BodyState
	{
		DirectX::XMFLOAT3 Position = { 0.0f, 0.0f, 0.0f };
		DirectX::XMFLOAT3 Velocity = { 0.0f, 0.0f, 0.0f };
	};

public:
	RagdollComponent() noexcept;

	// 定義の設定(非所有. 参照中の生存期間は呼び出し側で管理する).
	const RagdollDefinition* GetDefinition() const noexcept { return m_pDefinition; }
	// 有効中の設定変更は受け付けない.
	void SetDefinition(const RagdollDefinition* pDefinition);

	// アニメーション姿勢(ボーンワールド位置)を受け取り、物理姿勢へ引き継いで活性化する.
	// 既にActiveの場合はfalse(二重生成しない). Definition未設定/空もfalse.
	bool Activate(const std::vector<DirectX::XMFLOAT3>& BoneWorldPositions);

	// 非活性化して内部状態を破棄する(非Active時はfalse).
	bool Deactivate() noexcept;

	// 状態を初期化する(Deactivateと同義だが冪等).
	void Reset() noexcept;

	bool IsActive() const noexcept { return m_State == eState::Active; }

	/**********************************************************
	* @brief     : 物理ステップを進める.
	* @param[in] : DeltaTime   経過時間(秒).
	* @param[in] : Gravity     重力加速度.
	* @param[in] : DampingRate 速度の減衰率.
	**********************************************************/
	void Update(float DeltaTime, float Gravity = 20.0f, float DampingRate = 0.5f);

	const std::vector<BodyState>& GetBodyStates() const noexcept { return m_Bodies; }
	// 活性化時の親ボーン番号を取得する.
	const std::vector<int>& GetParentIndices() const noexcept { return m_ParentIndices; }

	// 各ボディの平行移動行列を取得する.
	std::vector<DirectX::XMFLOAT4X4> GetBodyMatrices() const;

private:
	enum class eState : uint8_t
	{
		Inactive = 0,
		Active,
		_MAX,
	};

	// 親子間距離を初期長へ保つ位置ベース制約を解決する.
	void SolveConstraints();

private:
	const RagdollDefinition* m_pDefinition; // 定義(非所有).
	eState m_State;                        // 活性状態.
	std::vector<BodyState> m_Bodies;        // Definition.Bonesと同じ順序.
	std::vector<float>     m_RestLengths;   // 親子間の静止距離(Activate時に記録).
	std::vector<int>       m_ParentIndices; // 活性化時の親ボーン番号.
};
