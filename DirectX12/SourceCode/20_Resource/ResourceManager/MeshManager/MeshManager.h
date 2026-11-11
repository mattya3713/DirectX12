#pragma once


#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class DirectX12;
class PMDActor;
class PMDRenderer;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2025/05/12.
* @brief     : PMDメッシュを管理する.
**********************************************************************************/
class MeshManager final
{
public:
	MeshManager();
	~MeshManager();

	MeshManager(const MeshManager&)            = delete;
	MeshManager& operator=(const MeshManager&) = delete;

	/**********************************************************
	* @brief     : PMDメッシュを読み込む. 同名は差し替える.
	* @param[in] : Dx12     互換用の引数. 描画基盤はRendererが保持する.
	* @param[in] : Renderer PMD描画処理.
	* @return    : bool     読み込みを完了した場合はtrue.
	**********************************************************/
	static bool LoadPMDMesh(DirectX12& Dx12, PMDRenderer& Renderer);

	// PMDメッシュの取得. 再読込で同名を差し替えるまで有効. 未登録はデバッグ診断後にnullptr.
	static PMDActor* GetPMDMesh(const std::string& Name);

	// PMDメッシュ名の一覧を取得. 管理サービスが無い場合は空.
	static std::vector<std::string> GetPMDMeshList();

private:
	std::unordered_map<std::string, std::unique_ptr<PMDActor>> m_PMDMesh; // PMDメッシュ.

	std::vector<std::string> m_PMDMeshList; // PMDメッシュ名の一覧.
};
