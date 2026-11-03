#pragma once

#if _DEBUG

#include <cassert>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "json/json.hpp"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026-08-23.
* @brief     : DebugBridgeのハンドラで発生したエラー.
**********************************************************************************/
class DebugBridgeError final : public std::runtime_error
{
public:
	/**********************************************************
	* @brief     : エラーを初期化する.
	* @param[in] : Code    エラーコード.
	* @param[in] : Message エラーメッセージ.
	**********************************************************/
	DebugBridgeError(std::string Code, const std::string& Message)
		: std::runtime_error{ Message }
		, m_Code            { std::move(Code) }
	{
	}

	// エラーコードの取得.
	const std::string& Code() const noexcept { return m_Code; }

private:
	std::string m_Code; // エラーコード.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026-08-23.
* @brief     : DebugBridgeのコマンドとハンドラを管理する.
**********************************************************************************/
class DebugBridgeRegistry final
{
public:
	// Payload(JSONオブジェクト)を受け取り、結果のpayload相当JSONを返す.
	// パラメータ不正はDebugBridgeError("E_INVALID_PARAMS", ...)を送出する.
	using Handler = std::function<nlohmann::json(const nlohmann::json& Payload)>;

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026-08-23.
	* @brief     : 登録済みコマンドの情報.
	**********************************************************************************/
	struct Entry
	{
		std::string Name;        // コマンド名.
		std::string Description; // コマンドの説明.
	};

public:
	/**********************************************************
	* @brief     : コマンドを登録する. 重複時はアサートする.
	* @param[in] : Name        コマンド名.
	* @param[in] : Description コマンドの説明.
	* @param[in] : Handler_    実行する処理.
	**********************************************************/
	// 登録はサーバー起動前にメインスレッドで行う.
	void Register(const std::string& Name, const std::string& Description, Handler Handler_)
	{
		const bool inserted{ m_Handlers.emplace(Name, Item{ Description, std::move(Handler_) }).second };
		if (!inserted) { assert(false && "DebugBridgeRegistry: duplicate command registration"); }
	}

	// 指定したコマンドが登録済みか.
	bool Contains(const std::string& Name) const { return m_Handlers.find(Name) != m_Handlers.end(); }

	// 登録済み一覧を取得する(protocol.list_commands / handshake応答用).
	std::vector<Entry> GetEntries() const
	{
		std::vector<Entry> entries{};
		for (const auto& [name, item] : m_Handlers) { entries.push_back({ name, item.Description }); }
		return entries;
	}

	/**********************************************************
	* @brief     : 登録済みハンドラを実行する.
	* @param[in] : Name    コマンド名.
	* @param[in] : Payload ハンドラへ渡すJSON.
	* @return    : ハンドラの実行結果.
	**********************************************************/
	// 未登録時はDebugBridgeErrorを送出する.
	nlohmann::json Execute(const std::string& Name, const nlohmann::json& Payload) const
	{
		const auto it{ m_Handlers.find(Name) };
		if (it == m_Handlers.end()) { throw DebugBridgeError("E_UNKNOWN_COMMAND", "unknown command: " + Name); }
		return it->second.Handler_(Payload);
	}

private:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026-08-23.
	* @brief     : 登録されたコマンドの内容.
	**********************************************************************************/
	struct Item
	{
		std::string Description; // コマンドの説明.
		Handler     Handler_;    // 実行する処理.
	};

private:
	std::map<std::string, Item> m_Handlers; // 登録済みハンドラ.
};

#endif // _DEBUG
