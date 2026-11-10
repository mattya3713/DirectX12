#pragma once

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/14.
* @brief     : 実行時ログ表示+コマンド入力(_DEBUG限定)のImGuiコンソールパネル.
*            : F4でトグル表示。RegisterCommand()で任意のコマンドを登録できる.
*            : インスタンスは初回Draw時に生成されServiceLocatorへ登録される
*            : (既存の呼び出し箇所(DebugConsole::Draw())を変更しないため).
**********************************************************************************/

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class DebugConsole final
{
public:
	using CommandArgs = std::vector<std::string>;
	using CommandHandler = std::function<void(const CommandArgs&)>;

	DebugConsole();

	// helpがthisをキャプチャし実インスタンスは固定位置で使うためコピー・ムーブを禁止する.
	DebugConsole(const DebugConsole&)            = delete;
	DebugConsole& operator=(const DebugConsole&) = delete;
	DebugConsole(DebugConsole&&)                 = delete;
	DebugConsole& operator=(DebugConsole&&)      = delete;

	// 保持中のログ+コマンド入力欄を毎フレーム表示する(F4でトグル. 入力実行は_DEBUG限定).
	static void Draw();

	/**********************************************************
	* @brief     : コマンドを登録する.
	* @param[in] : Name    コマンド名.
	* @param[in] : Handler コマンド実行時の処理.
	**********************************************************/
	void RegisterCommand(const std::string& Name, CommandHandler Handler);

	// 開いている間のF4は入力欄のみを切り替える(閉じている時は入力欄つきで開く).
	void ToggleVisible() noexcept { m_IsVisible = !m_IsVisible; }

	// ウィンドウ自体の表示状態への参照(Window一覧メニューのチェックボックスから直接束縛する).
	static bool& OpenRef() noexcept { return ms_bWindowOpen; }

private:
	// ビルトインコマンド(help/god/kill_boss等)を初回のみ登録する.
	void EnsureBuiltinCommands();

	// 入力文字列を解析して対応するコマンドを実行する.
	void Execute(const std::string& Line);

private:
	// 実行中のハンドラが同名再登録で破棄されないようshared_ptrで保持する.
	std::unordered_map<std::string, std::shared_ptr<CommandHandler>> m_Commands; // 登録済みコマンド(キー=小文字名).
	std::string                                     m_InputBuffer;   // 入力中の文字列.
	bool                                            m_IsVisible;          // 入力欄の表示状態.
	bool                                            m_IsBuiltinsRegistered; // ビルトイン登録済み.

	static bool ms_bWindowOpen; // ウィンドウ自体が表示中か(既定は非表示. Windowメニューから切り替える).
};
