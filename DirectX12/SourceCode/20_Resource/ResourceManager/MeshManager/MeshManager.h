#pragma once
#include "10_Ggraphic\\90_Legacy\\PMD\\PMDActor.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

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
	* @brief     : PMDメッシュを読み込む.
	* @param[in] : pDx12    DirectXの描画基盤.
	* @param[in] : Renderer PMD描画処理.
	* @return    : bool     読み込みを完了した場合はtrue.
	**********************************************************/
	static bool LoadPMDMesh(DirectX12& pDx12, PMDRenderer& Renderer);

	// PMDメッシュの取得.
	static PMDActor* GetPMDMesh(const std::string& Name);

	// PMDメッシュ名の一覧を取得.
	static std::vector<std::string> GetPMDMeshList();

private:
	std::unordered_map<std::string, std::unique_ptr<PMDActor>> m_PMDMesh; // PMDメッシュ.

	std::vector<std::string> m_PMDMeshList; // PMDメッシュ名の一覧.
};
