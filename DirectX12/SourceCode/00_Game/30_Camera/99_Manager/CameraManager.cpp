#include "stdafx.h"
#include "CameraManager.h"

#include <stdexcept>
#include <utility>

// 初期化.
CameraManager::CameraManager()
	: m_Cameras			{}
	, m_pActiveCamera	{ nullptr }
	, m_OneShotReturns	{}
	, m_ActiveName		{}
{
}

// 終了.
CameraManager::~CameraManager() = default;

// カメラの登録.
void CameraManager::Register(std::string_view Name, std::unique_ptr<CameraBase> upCamera)
{
	if (!upCamera) { throw std::invalid_argument("CameraManager: camera is null."); }

	auto key = std::string(Name);
	auto it = m_Cameras.find(key);

	// 同名再登録でアクティブカメラ自身が破棄される場合は、破棄前に非アクティブ化して
	// 参照を切る(m_pActiveCameraのダングリング防止. シーン往復時の再登録や
	// PlayOneShotの同名列連続再生で発生しうる).
	if (it != m_Cameras.end() && m_pActiveCamera == it->second.get()) {
		m_pActiveCamera->OnDeactivated();
		m_pActiveCamera = nullptr;
	}

	m_Cameras.insert_or_assign(key, std::move(upCamera));
	m_OneShotReturns.erase(key);
}

// 使用するカメラの切り替え.
void CameraManager::SetActive(std::string_view Name)
{
	std::string name{ Name };
	auto it = m_Cameras.find(name);
	if (it == m_Cameras.end()) {
		throw std::runtime_error(name + "という名前のカメラは登録されていません。");
	}
	if (m_pActiveCamera && m_pActiveCamera != it->second.get()) {
		m_pActiveCamera->OnDeactivated();
	}
	m_pActiveCamera = it->second.get();
	m_ActiveName = std::move(name);
	m_pActiveCamera->OnActivated();
}

// 使用中のカメラを取得.
CameraBase* CameraManager::GetActive() const noexcept
{
	return m_pActiveCamera;
}

// 登録名からカメラを取得.
CameraBase* CameraManager::Find(std::string_view Name) const
{
	auto it = m_Cameras.find(std::string(Name));
	return it != m_Cameras.end() ? it->second.get() : nullptr;
}

// 使用中のカメラを更新.
void CameraManager::Update()
{
	if (m_pActiveCamera) {
		m_pActiveCamera->Update();
	}
}

// 演出カメラの再生.
void CameraManager::PlayOneShot(std::string_view Name, std::vector<CameraKeyframe> Keyframes, bool IsRelativeToFirst)
{
	// 戻り先はこの時点でアクティブだったカメラの名前(KeyframeCamera再生後に自動で戻す).
	std::optional<std::string> return_to{};
	if (m_pActiveCamera) {
		return_to = m_ActiveName;
		// 中断中の演出を再生するときは、その演出の元の戻り先を引き継ぐ.
		auto current = return_to;
		for (size_t i{}; current && i <= m_OneShotReturns.size(); ++i) {
			const auto it = m_OneShotReturns.find(*current);
			if (it == m_OneShotReturns.end()) { break; }
			if (*current == Name) {
				return_to = it->second;
				break;
			}
			current = it->second;
		}
	}

	auto up_camera = std::make_unique<KeyframeCamera>(std::move(Keyframes), IsRelativeToFirst, [this, return_to] { if (return_to) { SetActive(*return_to); } });
	Register(Name, std::move(up_camera));
	m_OneShotReturns[std::string(Name)] = std::move(return_to);
	SetActive(Name);
}
