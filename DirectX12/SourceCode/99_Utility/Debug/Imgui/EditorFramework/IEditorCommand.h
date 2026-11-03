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

	// 操作を適用する(Redo時にも呼ばれる).
	virtual void Execute() = 0;

	// 操作を取り消す.
	virtual void Undo() = 0;

	// 操作名を取得(返された文字列の所有権は持たない).
	virtual const char* GetLabel() const = 0;
};
