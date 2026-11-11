#include "MeshManager.h"
#include "10_Ggraphic/90_Legacy/PMD/PMDActor.h"
#include "10_Ggraphic\\90_Legacy\\PMD\\PMDRenderer.h"
#include "99_Utility\\String\\String.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include <filesystem>
#include <utility>

namespace {
	constexpr char SOURCE_DIRECTORY[]{ "In" };
}

// 初期化.
MeshManager::MeshManager()
	: m_PMDMesh{ }
	, m_PMDMeshList{ }
{	
}

// 終了.
MeshManager::~MeshManager() = default;

// PMDメッシュの読み込み.
bool MeshManager::LoadPMDMesh(DirectX12&, PMDRenderer& Renderer)
{
	MeshManager* p_manager{ ServiceLocator::Get<MeshManager>() };
	if (!p_manager) { return false; }

	try
	{
		for (const auto& entry : std::filesystem::recursive_directory_iterator{ SOURCE_DIRECTORY })
		{
			if (!entry.is_regular_file()) { continue; }

			const auto extension = entry.path().extension();
			if (extension != ".pmd" && extension != ".PMD") { continue; }

			const std::string file_name{ entry.path().stem().string() };
			const std::string file_path{ MyString::WStringToString(entry.path().wstring()) };
			auto mesh = std::make_unique<PMDActor>(file_path.c_str(), Renderer);

			auto [entry_it, inserted] = p_manager->m_PMDMesh.try_emplace(file_name, std::move(mesh));
			if (!inserted)
			{
				entry_it->second = std::move(mesh);
				continue;
			}

			// 一覧に追加できなかった場合は、今回の登録を取り消す.
			try
			{
				p_manager->m_PMDMeshList.emplace_back(file_name);
			}
			catch (...)
			{
				p_manager->m_PMDMesh.erase(entry_it);
				throw;
			}
		}
	}
	catch (const std::exception& e)
	{
		// エラーメッセージを表示.
		const std::wstring error{ MyString::StringToWString(e.what()) };
		_ASSERT_EXPR(false, error.c_str());
		return false;
	}
	return true;
}

// PMDメッシュを取得.
PMDActor* MeshManager::GetPMDMesh(const std::string& Name)
{
	const MeshManager* cp_manager{ ServiceLocator::Get<MeshManager>() };
	if (!cp_manager) { return nullptr; }
	const auto model_it{ cp_manager->m_PMDMesh.find(Name) };
	if (model_it != cp_manager->m_PMDMesh.end()) { return model_it->second.get(); }
	_ASSERT_EXPR(false, L"Not Error Message");
	return nullptr;
}

// PMDメッシュ名の一覧を取得.
std::vector<std::string> MeshManager::GetPMDMeshList()
{
	const MeshManager* cp_manager{ ServiceLocator::Get<MeshManager>() };
	return cp_manager ? cp_manager->m_PMDMeshList : std::vector<std::string>{};
}
