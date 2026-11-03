#pragma once

// 参考: https://shinh.skr.jp/template/singleton.html

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2025/05/12.
* @brief     : 派生クラスのインスタンスを一つだけ保持する.
* @pattern   : Singleton.
**********************************************************************************/

template<typename T>
class Singleton
{
public:
	// インスタンスを取得する.
	static T* GetInstance()
	{
		static T instance;
		return &instance;
	}

protected:
	Singleton() {};
	virtual ~Singleton() {};

private:
	Singleton(const Singleton&) = delete;
	Singleton& operator=(const Singleton&) = delete;
};
