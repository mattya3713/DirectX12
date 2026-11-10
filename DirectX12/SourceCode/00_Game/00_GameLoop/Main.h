#pragma once
#include <memory>
#if _DEBUG
#include <filesystem>
#endif
#include <Windows.h>

class DirectX12;
class CameraManager;
class GameTime;
class MeshManager;
class KeyInput;
class Mouse;
class Input;
class VirtualPad;
class ImGuiManager;
class SceneManager;
class PostProcessPipeline;
class SoundManager;
class CollisionDetector;
class CombatCoordinator;
class EventBus;
class DebugBridgeServer;
class DebugLog;
#if _DEBUG
class DebugColliderRenderer;
#endif

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2025/05/12.
* @brief     : ゲームの初期化とメインループを管理する.
**********************************************************************************/
class Main final
{
public:
	Main();
	~Main();

	Main(const Main&)            = delete;
	Main& operator=(const Main&) = delete;

	HRESULT Create();	// 構築処理.
	HRESULT LoadData();	// データロード処理.
	void Update();
	void Draw();
	void Release();		// 解放処理.

	int Loop();		// メインループ.

	/**********************************************************
	* @brief     : ウィンドウを初期化する.
	* @param[in] : hInstance インスタンスハンドル.
	* @param[in] : x         予約済み(現在は中央に配置).
	* @param[in] : y         予約済み(現在は中央に配置).
	* @param[in] : width     ウィンドウの幅.
	* @param[in] : height    ウィンドウの高さ.
	* @return    : HRESULT   初期化結果.
	**********************************************************/
	HRESULT InitWindow(
		HINSTANCE hInstance,
		int x, int y,
		int width, int height );

private:
	/**********************************************************
	* @brief     : ウィンドウメッセージを処理する.
	* @param[in] : hWnd   ウィンドウハンドル.
	* @param[in] : uMsg   メッセージ.
	* @param[in] : wParam メッセージの追加情報.
	* @param[in] : lParam メッセージの追加情報.
	* @return    : LRESULT メッセージの処理結果.
	**********************************************************/
	static LRESULT CALLBACK MsgProc(
		HWND hWnd, UINT uMsg,
		WPARAM wParam, LPARAM lParam );

#if _DEBUG
	// デバッグ通信を開始.
	void StartDebugBridge();
	// 固定ステップ検証用の要求を登録.
	void RegisterDebugReplay();
	/**********************************************************
	* @brief     : タイトル検証用の入力を設定する.
	* @param[in] : Frame     経過フレーム.
	* @param[in] : ExitProbe 終了検証中か.
	* @param[in] : MoveProbe 移動検証中か.
	**********************************************************/
	void SetTitleProbeInput(unsigned long long Frame, bool ExitProbe, bool MoveProbe);
	/**********************************************************
	* @brief     : タイトル検証の画像と移動位置を保存する.
	* @param[in] : Directory 保存先.
	* @param[in] : Frame     経過フレーム.
	* @param[in] : ExitProbe 終了検証中か.
	* @param[in] : MoveProbe 移動検証中か.
	**********************************************************/
	void CaptureTitleProbe(const std::filesystem::path& Directory, unsigned long long Frame, bool ExitProbe, bool MoveProbe);
	// 固定ステップ検証の結果を通知.
	void FinishDebugReplay();
	// デバッグ要求とドッキングホストを更新.
	void UpdateDebug();
#endif

private:
	HWND m_hWnd; // ウィンドウハンドル.

	std::shared_ptr<DirectX12> m_pDx12;           // 描画基盤.
	bool                       m_IsGraphicsReady; // 描画基盤が初期化済みか.

	std::unique_ptr<CameraManager> m_upCameraManager; // カメラ管理.
	std::unique_ptr<GameTime>      m_upGameTime;      // ゲーム全体の時計.
	std::unique_ptr<MeshManager>   m_upMeshManager;   // メッシュ管理.

	std::unique_ptr<KeyInput>   m_upKeyInput;   // キー入力.
	std::unique_ptr<Mouse>      m_upMouse;      // マウス入力.
	std::unique_ptr<Input>      m_upInput;      // 入力の統合窓口.
	std::unique_ptr<VirtualPad> m_upVirtualPad; // アクション入力.

	std::unique_ptr<ImGuiManager> m_upImGuiManager; // ImGui管理.
	std::unique_ptr<DebugLog>     m_upDebugLog;     // 実行時ログ.
	std::unique_ptr<SceneManager> m_upSceneManager; // シーン管理.
	std::unique_ptr<PostProcessPipeline> m_upPostProcess; // ポストプロセス.
	std::unique_ptr<SoundManager> m_upSoundManager; // SE再生.
	std::unique_ptr<CollisionDetector> m_upCollisionDetector; // 当たり判定検出.
	std::unique_ptr<CombatCoordinator> m_upCombatCoordinator; // 戦闘演出の仲介.
	std::unique_ptr<EventBus> m_upEventBus; // イベント通知.
#if _DEBUG
	std::unique_ptr<DebugBridgeServer> m_upDebugBridgeServer; // 外部エディタとの通信.
	std::unique_ptr<DebugColliderRenderer> m_upDebugColliderRenderer; // 当たり判定の可視化.
#endif
};
