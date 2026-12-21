// 固定ステップQA用のキャプチャ間引きポリシー.
// 単調増加のステップ番号に対して、毎Nステップの採用と重要ステップ窓の通過を決める.
// RunFixedStepQa.ps1 の採用条件を単体で確認するテスト用の参照実装.
#pragma once

#include <cstdint>
#include <vector>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/09.
* @brief     : 重要ステップ範囲(両端を含む).
**********************************************************************************/
struct CaptureStepRange
{
	std::uint64_t Begin;  // 開始ステップ.
	std::uint64_t End;    // 終了ステップ(開始以上).
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/09.
* @brief     : ステップのキャプチャ要否を決めるクラス.
**********************************************************************************/
class CaptureCadencePolicy final
{
public:

	CaptureCadencePolicy()
		: m_Interval        { 1 }
		, m_ImportantRanges {}
	{
	}

	// 間隔を設定する(0は不正で、設定は変わらない).
	bool SetCaptureInterval(std::uint64_t Interval) noexcept
	{
		if (Interval == 0) { return false; }
		m_Interval = Interval;
		return true;
	}

	/**********************************************************
	* @brief     : 重要ステップ範囲を追加する.
	* @param[in] : BeginStep 開始ステップ.
	* @param[in] : EndStep   終了ステップ.
	* @return    : bool      開始が終了より後の場合はfalse.
	**********************************************************/
	bool AddImportantRange(std::uint64_t BeginStep, std::uint64_t EndStep)
	{
		if (BeginStep > EndStep) { return false; }
		m_ImportantRanges.push_back({ BeginStep, EndStep });
		return true;
	}

	/**********************************************************
	* @brief     : 指定ステップの採用を返す.
	* @param[in] : StepIndex 対象のステップ番号(単調増加の連番).
	* @return    : bool      採用する場合はtrue.
	**********************************************************/
	bool ShouldCapture(std::uint64_t StepIndex) const noexcept
	{
		// 重要範囲は間隔より優先する.
		for (const CaptureStepRange& Range : m_ImportantRanges)
		{
			if (Range.Begin <= StepIndex && StepIndex <= Range.End) { return true; }
		}
		// 間隔に一致する番号だけを採用する.
		return (StepIndex % m_Interval) == 0;
	}

private:

	std::uint64_t m_Interval;      // 採用間隔(1なら全ステップ).
	std::vector<CaptureStepRange> m_ImportantRanges;  // 採用する重要範囲.
};
