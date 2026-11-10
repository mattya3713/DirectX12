#pragma once

#include <filesystem>
#include <memory>
#include <string>

struct Transform;
class MmdlActor;
class MmdlResource;
class MmdlRenderer;

#include "10_Ggraphic/30_Asset/Parser/IMesh.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/17.
* @brief     : アニメーション付きモデルをメッシュとして扱う.
**********************************************************************************/

class MMdlMesh final : public IMesh
{
public:
	/**********************************************************
	* @brief     : ファイルからモデルを作成.
	* @param[in] : FilePath モデルファイルのパス.
	* @param[in] : Renderer 描画に使うレンダラー(メッシュより長く保持する).
	**********************************************************/
	explicit MMdlMesh(const std::string& FilePath, MmdlRenderer& Renderer);
	/**********************************************************
	* @brief     : ファイルからモデルを作成.
	* @param[in] : FilePath モデルファイルのパス.
	* @param[in] : Renderer 描画に使うレンダラー(メッシュより長く保持する).
	**********************************************************/
	explicit MMdlMesh(const std::filesystem::path& FilePath, MmdlRenderer& Renderer);
	/**********************************************************
	* @brief     : 読み込み済みリソースからモデルを作成.
	* @param[in] : Resource 共有するモデルリソース.
	* @param[in] : Renderer 描画に使うレンダラー(メッシュより長く保持する).
	**********************************************************/
	MMdlMesh(std::shared_ptr<MmdlResource> Resource, MmdlRenderer& Renderer);
	~MMdlMesh() override;

	MMdlMesh(const MMdlMesh&)            = delete;
	MMdlMesh& operator=(const MMdlMesh&) = delete;
	MMdlMesh(MMdlMesh&&)                 = delete;
	MMdlMesh& operator=(MMdlMesh&&)      = delete;

	void Update() override;
	void Draw() override;
	void SetWorldTransform(const Transform& InTransform) override;
	void PlayNamedClip(const std::string& ClipName) override;
	void SetCurrentFrame(float ActionFrame) override;
	float GetCurrentAnimationSeconds() const override;
	void SetPlaybackSpeed(float Speed) override;
	void SetAnimationLooping(bool Loop) override;
	/**********************************************************
	* @brief     : 二つのアニメーションを合成する.
	* @param[in] : First  一つ目のクリップ名.
	* @param[in] : Second 二つ目のクリップ名.
	* @param[in] : Weight 合成の重み.
	* @return    : bool   合成の設定に成功した場合はtrue.
	**********************************************************/
	bool SetAnimationBlend(const std::string& First, const std::string& Second, float Weight) override;
	void SetFootIKEnabled(bool Enabled) override;

	// 所有するActorを取得. 返したポインタはメッシュの破棄時に無効になる.
	MmdlActor* GetActor() noexcept { return m_upActor.get(); }

	float GetLocalHeight() const override;
#if _DEBUG
	void DrawFootIKDebug() const override;
#endif

private:
	std::unique_ptr<MmdlActor> m_upActor; // モデルの再生と描画.
};
