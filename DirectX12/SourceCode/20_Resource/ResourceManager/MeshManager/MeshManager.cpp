#include "MeshManager.h"
#include "10_Ggraphic/90_Legacy/PMD/PMDActor.h"
#include "10_Ggraphic\\90_Legacy\\PMD\\PMDRenderer.h"
#include "99_Utility\\String\\String.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include <algorithm>
#include <filesystem>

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

	auto load_mesh = [&](const std::filesystem::directory_entry& Entry)
		{
			const std::string extension{ Entry.path().extension().string() };
			const std::string file_name{ Entry.path().stem().string() };
			const std::wstring file_path{ Entry.path().wstring() };

			if (extension != ".pmd" && extension != ".PMD") { return; }

			const std::string file_path_a{ MyString::WStringToString(file_path) };

			p_manager->m_PMDMesh[file_name] = std::make_unique<PMDActor>(file_path_a.c_str(), Renderer);
	
			p_manager->m_PMDMeshList.emplace_back(file_name);
		};

	try
	{
		std::filesystem::recursive_directory_iterator dir_it(SOURCE_DIRECTORY), end_it;
		std::for_each(dir_it, end_it, load_mesh);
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
