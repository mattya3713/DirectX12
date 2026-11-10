#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "10_Ggraphic/30_Asset/Parser/IMesh.h"

// 前方宣言.
class MstcActor;
class MstcRenderer;
struct Transform;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 静的モデルをメッシュとして扱う.
**********************************************************************************/

class MstcMesh final : public IMesh
{
public:
	/**********************************************************
	* @brief     : ファイルから静的モデルを作成.
	* @param[in] : FilePath モデルファイルのパス.
	* @param[in] : Renderer 描画に使うレンダラー(メッシュより長く保持する).
	**********************************************************/
	MstcMesh(const std::filesystem::path& FilePath, MstcRenderer& Renderer);
	~MstcMesh() override;

	MstcMesh(const MstcMesh&)            = delete;
	MstcMesh& operator=(const MstcMesh&) = delete;
	MstcMesh(MstcMesh&&)                 = delete;
	MstcMesh& operator=(MstcMesh&&)      = delete;

	void Update() override;
	void Draw() override;
	void SetWorldTransform(const Transform& InTransform) override;
	// 静的メッシュはアニメーション操作に対応しない.
	void PlayNamedClip(const std::string& ClipName) override {}
	void SetCurrentFrame(float ActionFrame) override {}
	float GetCurrentAnimationSeconds() const override { return 0.0f; }

	// 高さの取得は未対応.
	float GetLocalHeight() const override { return 0.0f; }

private:
	std::unique_ptr<MstcActor> m_upActor; // モデルの描画と変換.
};
