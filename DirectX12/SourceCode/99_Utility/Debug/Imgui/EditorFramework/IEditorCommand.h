#pragma once

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : エディタ操作の適用と取り消し.
*            : 操作前後の状態を再現できるよう実装する.
* @pattern   : Command.
**********************************************************************************/

class IEditorCommand
{
public:
	virtual ~IEditorCommand() = default;

	// 操作を適用する(Redo時にも呼ばれる). 実装により例外が発生する.
	virtual void Execute() = 0;

	// 操作を取り消す. 実装により例外が発生する.
	virtual void Undo() = 0;

	// 操作名を取得(返された文字列の所有権は呼び出し側に無く、有効期間は実装依存).
	virtual const char* GetLabel() const = 0;
};
