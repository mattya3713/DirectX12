#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "json/json.hpp"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : エディタで扱うノードの保存データ.
**********************************************************************************/

struct BTNodeDesc final
{
	BTNodeDesc()
		: Id			{ }
		, Type			{ }
		, Name			{ }
		, DecoratorMode	{ 0 }
		, MaxRetry		{ 1 }
		, Children		{ }
	{
	}

	// ノードの内容を比較.
	bool operator==(const BTNodeDesc& Other) const noexcept
	{
		return Id == Other.Id && Type == Other.Type && Name == Other.Name &&
		       DecoratorMode == Other.DecoratorMode && MaxRetry == Other.MaxRetry &&
		       Children == Other.Children;
	}

public:
	std::string Id;                      // 一意ID("n1"等. エディタが採番).
	std::string Type;                    // "Selector" / "Sequence" / "Decorator" / "Action".
	std::string Name;                    // 表示名(Actionは実行関数の識別子を兼ねる).
	int         DecoratorMode;           // Decorator専用(0=Invert, 1=AlwaysSucceed, 2=Retry).
	std::uint32_t MaxRetry;              // Decorator(Retry)専用.
	std::vector<std::string> Children;   // 子ノードID(Decorator/Rootは最大1件).
};

// 種類ごとの子ノード上限(Decorator=1、Action=0、それ以外=8).
int BTMaxChildren(const std::string& Type);

// 接続・循環・子数を検証し、問題がなければ空文字を返す.
std::string BTValidateModel(const class BTTreeModel& Model);

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : エディタのツリー構造を管理する.
**********************************************************************************/
class BTTreeModel final
{
public:
	BTTreeModel()
		: Nodes	{ }
		, RootId	{ }
	{
	}

	// ノード検索(見つからなければnullptr).
	const BTNodeDesc* Find(const std::string& Id) const;
	BTNodeDesc*       Find(const std::string& Id);

	/**********************************************************
	* @brief     : 新規ノードを追加する.
	* @param[in] : Type ノードの種類.
	* @param[in] : Name 表示名。空なら種類を使う.
	* @return    : std::string 追加したノードのID.
	**********************************************************/
	std::string AddNode(const std::string& Type, const std::string& Name);

	/**********************************************************
	* @brief     : ノードを親へ接続する.
	* @param[in] : ParentId 接続先の親ID.
	* @param[in] : ChildId  接続する子ID.
	* @return    : bool 接続できた場合はtrue.
	**********************************************************/
	bool Attach(const std::string& ParentId, const std::string& ChildId);

	// 親の子リストから外す(ノード自体は消さない). 親が見つからなければfalse.
	bool Detach(const std::string& ChildId);

	// 指定ノードの親IDを返す(根または未接続は空文字).
	std::string FindParentId(const std::string& ChildId) const;

	// 指定ノードとその部分木を削除する(根は削除不可→false).
	bool DeleteSubtree(const std::string& Id);

	// 部分木を複製する. 親に空きがなければ空文字を返す.
	std::string DuplicateSubtree(const std::string& Id);

	// 根が存在し、全ノードが根から到達可能か.
	bool IsConnected() const;

	// JSONへの変換.
	nlohmann::json ToJson() const;
	void           FromJson(const nlohmann::json& Data);

public:
	std::vector<BTNodeDesc> Nodes;  // ノード一覧.
	std::string             RootId; // 根ノードのID.
};
