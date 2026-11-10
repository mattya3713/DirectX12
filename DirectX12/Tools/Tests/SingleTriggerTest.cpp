#include "99_Utility/SingleTrigger/SingleTrigger.h"

int main()
{
	SingleTrigger trigger{};
	int calls{ 0 };
	int checks{ 0 };
	bool reset{ false };
	auto once{ [&calls]() { ++calls; } };
	auto ready{ [&checks, &reset]() { ++checks; return reset; } };
	trigger.CheckAndTrigger(once, ready);
	if (calls != 1 || checks != 0) { return 1; }
	trigger.CheckAndTrigger(once, ready);
	if (calls != 1 || checks != 1) { return 2; }
	// 解除を確認した回には実行せず、次の呼び出しで再実行する.
	reset = true;
	trigger.CheckAndTrigger(once, ready);
	if (calls != 1 || checks != 2) { return 3; }
	trigger.CheckAndTrigger(once, ready);
	if (calls != 2 || checks != 2) { return 4; }
	return 0;
}
