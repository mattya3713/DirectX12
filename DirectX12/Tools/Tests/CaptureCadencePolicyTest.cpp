// CaptureCadencePolicyの単体テスト(ゲーム本体に依存しない).
// ビルド例(DirectX12ディレクトリから):
//   cl /nologo /EHsc /std:c++20 /W4 /utf-8 Tools\Tests\CaptureCadencePolicyTest.cpp

#include <iostream>

#include "CaptureCadencePolicy.h"

namespace {

	int failures = 0;

	// 採用判定の期待値を確認する.
	void CheckCapture(bool Expected, std::uint64_t StepIndex, CaptureCadencePolicy& Policy)
	{
		if (Policy.ShouldCapture(StepIndex) != Expected)
		{
			std::cout << "[FAIL] StepIndex=" << StepIndex
				<< " expected=" << Expected << std::endl;
			++failures;
		}
	}

} // namespace

int main()
{
	// 既定は全ステップを採用する.
	{
		CaptureCadencePolicy policy{};
		for (std::uint64_t step = 0; step < 10; ++step)
		{
			CheckCapture(true, step, policy);
		}
	}

	// 間隔に一致する番号だけが採用される.
	{
		CaptureCadencePolicy policy{};
		policy.SetCaptureInterval(4);
		const std::uint64_t hit_steps[] = { 0, 4, 8, 40 };
		const std::uint64_t miss_steps[] = { 1, 3, 5, 39, 41 };
		for (std::uint64_t step : hit_steps) { CheckCapture(true, step, policy); }
		for (std::uint64_t step : miss_steps) { CheckCapture(false, step, policy); }
	}

	// 重要範囲は間隔を無視して採用される.
	{
		CaptureCadencePolicy policy{};
		policy.SetCaptureInterval(10);
		policy.AddImportantRange(12, 14);
		CheckCapture(true, 10, policy);
		CheckCapture(true, 12, policy);
		CheckCapture(true, 13, policy);
		CheckCapture(true, 14, policy);
		CheckCapture(false, 11, policy);
		CheckCapture(false, 15, policy);
	}

	// 範囲の両端と単一ステップの扱い.
	{
		CaptureCadencePolicy policy{};
		policy.SetCaptureInterval(10);
		policy.AddImportantRange(7, 7);
		CheckCapture(true, 7, policy);
		CheckCapture(false, 6, policy);
		CheckCapture(false, 8, policy);
	}

	// 不正な間隔・範囲は設定されない.
	{
		CaptureCadencePolicy policy{};
		policy.SetCaptureInterval(3);
		if (policy.SetCaptureInterval(0))
		{
			std::cout << "[FAIL] zero interval accepted" << std::endl;
			++failures;
		}
		// 不正入力の後も元の間隔設定を保つ.
		CheckCapture(true, 6, policy);
		CheckCapture(false, 8, policy);

		if (policy.AddImportantRange(5, 2))
		{
			std::cout << "[FAIL] reversed range accepted" << std::endl;
			++failures;
		}
		policy.AddImportantRange(20, 21);
		CheckCapture(false, 5, policy);
		CheckCapture(true, 20, policy);
		CheckCapture(true, 21, policy);
	}

	std::cout << (failures == 0 ? "ALL PASS" : "TEST FAILED") << std::endl;
	return failures == 0 ? 0 : 1;
}
