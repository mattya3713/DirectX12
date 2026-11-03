#include "MeshManager.h"
#include "10_Ggraphic/90_Legacy/PMD/PMDActor.h"
#include "10_Ggraphic\\90_Legacy\\PMD\\PMDRenderer.h"
#include "99_Utility\\String\\String.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include <filesystem>

static constexpr char DEFORECONVERSIONFILEPATH[]	= "In";

// 初期化.
MeshManager::MeshManager()
	: m_PMDMesh{ }
	, m_PMDMeshList{ }
{	
}

// 終了.
MeshManager::~MeshManager()
{
}

// PMDメッシュの読み込み.
bool MeshManager::LoadPMDMesh(DirectX12& pDx12, PMDRenderer& Renderer)
{
	MeshManager* pI = ServiceLocator::Get<MeshManager>();

	auto LoadMesh = [&](const std::filesystem::directory_entry& Entry)
		{
			const std::string	Extension = Entry.path().extension().string();	// 拡張子.
			const std::string	FileName  = Entry.path().stem().string();		// ファイル名.
			const std::wstring	FilePath  = Entry.path().wstring();				// ファイルパス.

			if (Extension != ".pmd" && Extension != ".PMD") { return; }

			const std::string FilePathA = MyString::WStringToString(FilePath);

			pI->m_PMDMesh[FileName] = std::make_unique<PMDActor>(FilePathA.c_str(), Renderer);
	
			pI->m_PMDMeshList.emplace_back(FileName);
		};

	try
	{
		std::filesystem::recursive_directory_iterator dir_it(DEFORECONVERSIONFILEPATH), end_it;
		std::for_each(dir_it, end_it, LoadMesh);
	}
	catch (const std::exception& e)
	{
		// エラーメッセージを表示.
		std::wstring WStr = MyString::StringToWString(e.what());
		_ASSERT_EXPR(false, WStr.c_str());
		return false;
	}
	return true;
}

PMDActor* MeshManager::GetPMDMesh(const std::string& Name)
{
	const MeshManager* cp_manager = ServiceLocator::Get<MeshManager>();
	const auto model_it = cp_manager->m_PMDMesh.find(Name);
	if (model_it != cp_manager->m_PMDMesh.end()) { return model_it->second.get(); }
	_ASSERT_EXPR(false, L"Not Error Message");
	return nullptr;
}

// PMDメッシュ名の一覧を取得.
std::vector<std::string> MeshManager::GetPMDMeshList()
{
	return ServiceLocator::Get<MeshManager>()->m_PMDMeshList;
}
