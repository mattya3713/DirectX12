#include "99_Utility/ECS/World.h"

#include <stdexcept>

namespace {
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : コピーは成功しムーブ代入は失敗する検証用データ.
	**********************************************************************************/
	struct CopySafe final
	{
		explicit CopySafe(int InValue) : Value{ InValue } {}
		CopySafe(const CopySafe&) = default;
		CopySafe(CopySafe&&) = default;
		CopySafe& operator=(const CopySafe&) noexcept = default;
		CopySafe& operator=(CopySafe&& Other)
		{
			Value = Other.Value;
			Other.Value = -1;
			throw std::runtime_error("move");
		}

		int Value; // 格納する値.
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/10.
	* @brief     : ムーブ代入の回数を記録する検証用データ.
	**********************************************************************************/
	struct MoveSafe final
	{
		/**********************************************************
		* @brief     : 値と回数の記録先を設定する.
		* @param[in] : InValue 格納する値.
		* @param[in] : pMoves  ムーブ回数の記録先.
		**********************************************************/
		explicit MoveSafe(int InValue, int* pMoves) : Value{ InValue }, pMoveCount{ pMoves } {}
		MoveSafe(const MoveSafe&) = default;
		MoveSafe(MoveSafe&&) = default;
		MoveSafe& operator=(const MoveSafe&) noexcept = default;
		MoveSafe& operator=(MoveSafe&& Other) noexcept
		{
			Value = Other.Value;
			pMoveCount = Other.pMoveCount;
			++*pMoveCount;
			return *this;
		}

		int Value;       // 格納する値.
		int* pMoveCount; // ムーブ回数の記録先(非所有).
	};
}

int main()
{
	// 例外を出すムーブ代入を避け、生存する要素を保持する.
	ECS::World world{};
	const auto first{ world.CreateEntity() };
	const auto survivor{ world.CreateEntity() };
	world.AddComponent<CopySafe>(first, 1);
	world.AddComponent<CopySafe>(survivor, 2);
	if (!world.DestroyEntity(first)) { return 1; }
	world.FlushDestroyed();
	if (world.IsAlive(first) || !world.IsAlive(survivor)) { return 2; }
	const auto* cp_value{ world.GetComponent<CopySafe>(survivor) };
	if (!cp_value || cp_value->Value != 2) { return 3; }

	// 例外を出さないムーブ代入は、末尾要素の移動に使う.
	ECS::ComponentStorage<MoveSafe> storage{};
	int moves{};
	const ECS::Entity first_entity{ 0, 1 };
	const ECS::Entity second_entity{ 1, 1 };
	storage.Add(first_entity, MoveSafe{ 3, &moves });
	storage.Add(second_entity, MoveSafe{ 4, &moves });
	if (!storage.Remove(first_entity) || moves != 1 || !storage.TryGet(second_entity) || storage.TryGet(second_entity)->Value != 4) { return 4; }
	return 0;
}
