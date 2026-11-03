#pragma once

#include <DirectXMath.h>
#include <filesystem>
#include <string>
#include <vector>

#include "json/json.hpp"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : ラグドールに使うボーンと物理情報.
**********************************************************************************/
struct RagdollBoneDesc
{
	std::string            BoneName;                 // 対象ボーン名(Mmdlのボーン名と一致させる).
	int                    ParentIndex  = -1;        // 親Bones index(-1=根. 制約生成に使用).
	float                  Mass         = 1.0f;        // 質量.
	DirectX::XMFLOAT3      ColliderHalf = { 0.1f, 0.1f, 0.1f }; // Box近似の半サイズ.
	DirectX::XMFLOAT3      LocalOffset  = { 0.0f, 0.0f, 0.0f }; // ボーン原点からのオフセット.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : キャラクターのラグドールを定義する.
**********************************************************************************/
class RagdollDefinition final
{
public:
	// JSONへ保存する.
	bool SaveJson(const std::filesystem::path& FilePath) const;
	// JSONから読み込む(失敗時は元の定義を保持する).
	bool LoadJson(const std::filesystem::path& FilePath);

	// Boss撃破用のサンプル定義(ボーン名は実機骨格確認後に調整).
	static RagdollDefinition CreateBossDefault();

	// 空かどうか.
	bool IsEmpty() const noexcept { return Bones.empty(); }

public:
	std::string Name;                   // 定義名.
	std::vector<RagdollBoneDesc> Bones; // ボーンの定義.
};
