#pragma once

#include <string>
#include <vector>

#include "json/json.hpp"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : UI要素の配置と表示内容.
**********************************************************************************/

struct UIElementDesc final
{
	std::string Id;                    // 一意ID("ui1"等. エディタが採番).
	std::string Type;                  // "Sprite" / "Text".
	std::string Name;                  // 表示名.
	std::string ImageId;               // Sprite用の画像アセット識別子.
	std::string Text;                  // Text用の文字列.
	float       AnchorX     = 0.5f;    // アンカーX(画面幅に対する比0〜1).
	float       AnchorY     = 0.5f;    // アンカーY(画面高さに対する比0〜1).
	float       OffsetX     = 0.0f;    // アンカーからのオフセットX(px).
	float       OffsetY     = 0.0f;    // アンカーからのオフセットY(px).
	float       Width       = 100.0f;  // 幅(px).
	float       Height      = 32.0f;   // 高さ(px).
	float       RotationDeg = 0.0f;    // 回転角(度. 要素中心周り).
	int         Layer       = 0;       // レイヤー深度(大きいほど前面).
	float       ColorR      = 1.0f;    // 色(R).
	float       ColorG      = 1.0f;    // 色(G).
	float       ColorB      = 1.0f;    // 色(B).
	float       ColorA      = 1.0f;    // 色(A).
	bool        IsVisible   = true;    // 表示状態.

	bool operator==(const UIElementDesc& Other) const noexcept
	{
		return Id == Other.Id && Type == Other.Type && Name == Other.Name &&
		       ImageId == Other.ImageId && Text == Other.Text &&
		       AnchorX == Other.AnchorX && AnchorY == Other.AnchorY &&
		       OffsetX == Other.OffsetX && OffsetY == Other.OffsetY &&
		       Width == Other.Width && Height == Other.Height &&
		       RotationDeg == Other.RotationDeg && Layer == Other.Layer &&
		       ColorR == Other.ColorR && ColorG == Other.ColorG &&
		       ColorB == Other.ColorB && ColorA == Other.ColorA &&
		       IsVisible == Other.IsVisible;
	}

	bool operator!=(const UIElementDesc& Other) const noexcept
	{
		return !(*this == Other);
	}
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : UI要素の配置と保存データを管理する.
**********************************************************************************/

class UILayoutModel final
{
public:
	std::vector<UIElementDesc> Elements;

	// 要素検索(見つからなければnullptr).
	const UIElementDesc* Find(const std::string& Id) const;
	UIElementDesc*       Find(const std::string& Id);

	/**********************************************************
	* @brief     : 新規要素を追加する.
	* @param[in] : Type 要素の種類.
	* @param[in] : Name 表示名. 空の場合はIDを使う.
	* @return    : 採番したID.
	**********************************************************/
	std::string AddElement(const std::string& Type, const std::string& Name);
	// 要素を削除する(存在しなければfalse).
	bool RemoveElement(const std::string& Id);
	// 要素を複製し、新しいIDを返す(存在しなければ空文字).
	std::string DuplicateElement(const std::string& Id);

	/**********************************************************
	* @brief     : アンカーとオフセットから描画位置を求める.
	* @param[in] : Element      対象の要素.
	* @param[in] : ScreenWidth  画面の幅(px).
	* @param[in] : ScreenHeight 画面の高さ(px).
	* @param[out]: OutX         計算したX座標(px).
	* @param[out]: OutY         計算したY座標(px).
	**********************************************************/
	static void GetPosition(const UIElementDesc& Element, float ScreenWidth, float ScreenHeight, float& OutX, float& OutY);

	// レイヤー昇順(同値は登録順)に並べ替えた要素IDリストを返す.
	std::vector<std::string> GetSortedIdsByLayer() const;

	// JSON変換.
	nlohmann::json ToJson() const;
	// 形式が不正な場合はfalseを返し、現在の要素を保持する.
	bool FromJson(const nlohmann::json& Data);

	/**********************************************************
	* @brief     : Undo履歴用にモデルを比較する.
	* @param[in] : A 比較するモデル.
	* @param[in] : B 比較するモデル.
	* @return    : 全要素が等しければtrue.
	**********************************************************/
	static bool Equal(const UILayoutModel& A, const UILayoutModel& B);
};
