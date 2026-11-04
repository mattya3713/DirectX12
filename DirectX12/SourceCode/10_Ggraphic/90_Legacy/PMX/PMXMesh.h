#pragma once

#include <memory>
#include <string>

#include "10_Ggraphic/30_Asset/Parser/IMesh.h"

struct Transform;
class PMXActor;
class MmdlRenderer;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : PMXActorをラップし、MeshObjectから必要な最低限の操作だけを見せるクラス.
**********************************************************************************/

class PMXMesh final : public IMesh
{
public:
	/**********************************************************
	* @brief     : PMXモデルを読み込む.
	* @param[in] : FilePath PMXファイルのパス.
	* @param[in] : Renderer 描画に使うレンダラー.
	**********************************************************/
	PMXMesh(const std::string& FilePath, MmdlRenderer& Renderer);
	~PMXMesh() override;

	PMXMesh(const PMXMesh&)            = delete;
	PMXMesh& operator=(const PMXMesh&) = delete;
	PMXMesh(PMXMesh&&)                 = delete;
	PMXMesh& operator=(PMXMesh&&)      = delete;
	
	void Update() override;
	void Draw() override;

	// ワールド変換を反映する(GameObject::GetTransform()等から渡す).
	void SetWorldTransform(const Transform& InTransform) override;

	void PlayNamedClip(const std::string& ClipName) override;
	void SetCurrentFrame(float ActionFrame) override;
	float GetCurrentAnimationSeconds() const override;

	// モーション(VMD)を読み込み再生を開始する.
	void LoadMotion(const std::string& VmdFilePath);

	// 再生を開始する(コンストラクタ時点で読み込まれているモーションを使う).
	void Play();

	/**********************************************************
	* @brief     : アニメーションの再生範囲と速度を設定する.
	* @param[in] : StartFrame 開始フレーム.
	* @param[in] : EndFrame   終了フレーム.
	* @param[in] : Speed      再生速度.
	**********************************************************/
	void ApplyAnimationClip(float StartFrame, float EndFrame, float Speed);

#if _DEBUG
	float GetLocalHeight() const override;
#endif

private:
	std::unique_ptr<PMXActor> m_pActor; // 描画とモーションを管理するモデル.
};
