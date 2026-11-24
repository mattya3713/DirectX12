#pragma once

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2024/09/10.
* @brief     : 全般的な共通インクルードとウィンドウ・FPS定数.
**********************************************************************************/

// 警告C4005(マクロ再定義)のコード分析・警告を抑制する.
#pragma warning(disable:4005)

// Windows.hのmin/maxマクロがstd::min/maxと競合するため、Windows.hより先に無効化する.
#ifndef NOMINMAX
#define NOMINMAX
#endif

// Windows SDK.
#include <Windows.h>
#include <crtdbg.h>

// 標準ライブラリ.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// DirectX SDK.
#include <D3D12.h>
#include <dxgi1_6.h>
#include <DirectXMath.h>
#include <dsound.h>

// プロジェクト共通ユーティリティ.
#include "99_Utility/Assert/Assert.inl"
#include "99_Utility/Math/Math.h"
#include "99_Utility/ComPtr/ComPtr.h"

// リンクライブラリ.
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dsound.lib")
#pragma comment(lib, "DirectXTex.lib")

//=================================================================================
// 定数.
//=================================================================================
inline constexpr int   WND_W  = 1280;    // ウィンドウ幅(px).
inline constexpr float WND_WF = 1280.0f; // ウィンドウ幅(px, float).
inline constexpr int   WND_H  = 720;     // ウィンドウ高さ(px).
inline constexpr float WND_HF = 720.0f;  // ウィンドウ高さ(px, float).
inline constexpr int   FPS    = 60;      // 基準フレームレート(fps).
