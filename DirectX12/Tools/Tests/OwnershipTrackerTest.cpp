#include "99_Utility/ObjectPool/OwnershipTracker.h"

int main()
{
	OwnershipTracker<int> tracker{};
	int first{ 1 };
	int second{ 2 };
	const int* cp_observed{ &first };
	// 未登録と二重登録を検出する.
	if (tracker.Track(nullptr) || tracker.IsTracked(nullptr)) { return 1; }
	if (!tracker.Track(&first) || tracker.Track(&first)) { return 2; }
	if (!tracker.IsTracked(cp_observed) || tracker.IsTracked(&second)) { return 3; }
	if (!tracker.Track(&second) || tracker.ActiveCount() != 2) { return 4; }
	// 解除後は参照からも未登録になる.
	if (!tracker.Untrack(&first) || tracker.Untrack(&first)) { return 5; }
	if (tracker.IsTracked(cp_observed) || !tracker.IsTracked(&second)) { return 6; }
	if (!tracker.Untrack(&second) || tracker.ActiveCount() != 0) { return 7; }
	return 0;
}
