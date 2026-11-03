#pragma once

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/07.
* @brief     : 型ごとのサービス参照を管理する.
* @pattern   : Service Locator.
**********************************************************************************/

class ServiceLocator final
{
public:
	ServiceLocator() = delete;

	// サービスの設定(非所有。未登録時はnullptr、nullptrの登録で解除).
	template<typename T>
	static T* Get() noexcept
	{
		return GetSlot<T>();
	}
	template<typename T>
	static void Provide(T* Service) noexcept
	{
		GetSlot<T>() = Service;
	}

private:
	// 型ごとの登録先を取得.
	template<typename T>
	static T*& GetSlot() noexcept
	{
		static T* p_instance{ nullptr };
		return p_instance;
	}
};
