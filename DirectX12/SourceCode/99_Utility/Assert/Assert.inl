#pragma once

#include <stdexcept>
#include <type_traits>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <locale>
#include <memory>
#include <functional>
#include <utility>
#include <windows.h>        // HRESULT と Windows API の定義が含まれる
#include <d3dcompiler.h>    // Blobの定義が含まれる.

#include "99_Utility\\String\\String.h"

namespace MyAssert {

    // HRESULTを日本語として返す.
    static inline std::string_view HResultToJapanese(const HRESULT& Result)
    {
        switch (Result) {
        case E_ABORT:           return "操作は中止されました";
        case E_ACCESSDENIED:    return "一般的なアクセス拒否エラーが発生しました";
        case E_FAIL:            return "不特定のエラー";
        case E_HANDLE:          return "無効なハンドル";
        case E_INVALIDARG:      return "1 つ以上の引数が無効です";
        case E_NOINTERFACE:     return "そのようなインターフェイスはサポートされていません。";
        case E_NOTIMPL:         return "未実装";
        case E_OUTOFMEMORY:     return "必要なメモリの割り当てに失敗しました";
        case E_POINTER:         return "無効なポインター";
        case E_UNEXPECTED:      return "予期しないエラー";
        default:                return "未知のエラー";
        }
    }

    // エラーの説明とHRESULTの原因を組み合わせる.
    static inline std::string FormatErrorMessage(std::string_view ErrorMsg, const HRESULT& Result)
    {
        std::ostringstream ss;
        ss << ErrorMsg << " に失敗,\n 原因 : " << HResultToJapanese(Result);
        return ss.str();
    }

#ifdef UNICODE
    using RuntimeErrorMsg = std::wstring_view;

    // ワイド文字列の説明を例外に渡す文字列へ変換する.
    static inline std::string FormatErrorMessage(RuntimeErrorMsg ErrorMsg, const HRESULT& Result)
    {
        return FormatErrorMessage(MyString::WStringToString(std::wstring{ ErrorMsg }), Result);
    }
#else
    using RuntimeErrorMsg = std::string_view;
#endif

    /**********************************************************
    * @brief     : 関数を実行し、失敗時は例外を送出する.
    * @param[in] : ErrorMsg 実行する処理の説明.
    * @param[in] : Func     boolまたはHRESULTを返す関数.
    * @param[in] : Args     関数へ渡す引数.
    * @return    : bool     成功時はtrue.
    **********************************************************/
    template<typename FunctionPtr, typename ...FuncArgs,
        std::enable_if_t<
        std::is_same_v<std::invoke_result_t<FunctionPtr, FuncArgs...>, bool> ||
        std::is_same_v<std::invoke_result_t<FunctionPtr, FuncArgs...>, HRESULT>, int> = 0 >
    static inline bool IsFailed(
        RuntimeErrorMsg ErrorMsg,
        FunctionPtr && Func,
        FuncArgs&&... Args) noexcept(false)
    {
        // 関数の戻り値型を取得.
        using ResultType = std::invoke_result_t<FunctionPtr, FuncArgs...>;

        // 関数を実行.
        const ResultType result{ std::invoke(std::forward<FunctionPtr>(Func), std::forward<FuncArgs>(Args)...) };

        // エラー判定(HRESULT).
        if constexpr (std::is_same_v<ResultType, HRESULT>) {
            if (FAILED(result)) {
                throw std::runtime_error(FormatErrorMessage(ErrorMsg, result));
            }
        }
        // エラー判定(bool).
        else if constexpr (std::is_same_v<ResultType, bool>) {
            if (!result) {
#ifdef UNICODE
                throw std::runtime_error(MyString::WStringToString(std::wstring(ErrorMsg)));
#else
                throw std::runtime_error(std::string(ErrorMsg));
#endif
            }
        }

        return true;
    }

    /**********************************************************
    * @brief     : シェーダーのコンパイル失敗を例外で通知する.
    * @param[in] : Result   コンパイル結果.
    * @param[in] : ErrorMsg 診断を含むBlobの所有参照。成功時も解放する.
    **********************************************************/
    static inline void ErrorBlob(const HRESULT& Result, ID3DBlob* ErrorMsg)
    {
        // 受け取った参照は成功時も例外発生時も解放する.
        const auto release = [](ID3DBlob* pBlob) noexcept { if (pBlob) { pBlob->Release(); } };
        std::unique_ptr<ID3DBlob, decltype(release)> blob{ ErrorMsg, release };
        if (SUCCEEDED(Result)) {
            return;
        }

        if (Result == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)) {
            throw std::runtime_error(FormatErrorMessage(TEXT("ファイルが見当たりません"), Result));
        }
        if (!blob) {
            throw std::runtime_error(FormatErrorMessage(TEXT("ErrorMsg is null"), Result));
        }

        // シェーダー診断はバイト文字列として返される.
        std::string message{ static_cast<const char*>(blob->GetBufferPointer()), blob->GetBufferSize() };
        if (!message.empty() && message.back() == '\0') { message.pop_back(); }
        throw std::runtime_error(FormatErrorMessage(message, Result));
    }

} // namespace MyAssert.
