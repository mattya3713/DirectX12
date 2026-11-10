#pragma once
#include <cstddef>
#include <utility>      // std::swap を使用するためにインクルード.
#include <type_traits>  // std::is_convertible を使用するためにインクルード.

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/04.
* @brief     : COMオブジェクトの参照を管理する.
**********************************************************************************/

template <typename T>
class MyComPtr final {
public:
    // デフォルトコンストラクタ.
    MyComPtr() : m_ptr(nullptr) {}

    // ポインタを受け取るコンストラクタ.
    explicit MyComPtr(T* ptr) : m_ptr(ptr) {
        if (m_ptr) { AddRef(); }
    }

    // コピーコンストラクタ.
    MyComPtr(const MyComPtr& other) : m_ptr(other.m_ptr) {
        if (m_ptr) { AddRef(); }
    }

    // ムーブコンストラクタ.
    MyComPtr(MyComPtr&& other) noexcept : m_ptr(other.m_ptr) {
        other.m_ptr = nullptr; // 移動元を無効にする.
    }

    // コピー代入演算子.
    MyComPtr& operator=(const MyComPtr& other) {
        if (this != &other) {
            if (m_ptr) { m_ptr->Release(); }
            m_ptr = other.m_ptr;
            if (m_ptr) { m_ptr->AddRef(); }
        }
        return *this;
    }

    // ムーブ代入演算子.
    MyComPtr& operator=(MyComPtr&& other) noexcept {
        if (this != &other) {
            if (m_ptr) { m_ptr->Release(); }
            m_ptr = other.m_ptr;
            other.m_ptr = nullptr; // 移動元を無効にする.
        }
        return *this;
    }

    // 変換コピーコンストラクタ(U*がT*へ暗黙変換できる場合のみ. 例: MyComPtr<Derived> -> MyComPtr<Base>).
    template<typename U>
    MyComPtr(const MyComPtr<U>& Other) : m_ptr(Other.Get()) {
        static_assert(std::is_convertible<U*, T*>::value, "U* は T* へ変換できません.");
        if (m_ptr) { AddRef(); }
    }

    // 変換コピー代入演算子.
    template<typename U>
    MyComPtr& operator=(const MyComPtr<U>& Other) {
        static_assert(std::is_convertible<U*, T*>::value, "U* は T* へ変換できません.");
        T* new_ptr = Other.Get();
        if (new_ptr) { new_ptr->AddRef(); }
        if (m_ptr) { m_ptr->Release(); }
        m_ptr = new_ptr;
        return *this;
    }

    // デストラクタ.
    ~MyComPtr() {
        if (m_ptr) { m_ptr->Release(); }
    }

    // 内部ポインタの取得.
    T* Get() const noexcept { return m_ptr; }

    // ポインタのデリファレンス.
    T& operator*() const { return *m_ptr; }

    // ポインタへのアクセス.
    T* operator->() const { return m_ptr; }

	// ポインタの比較演算子.
    bool operator!() const noexcept { return m_ptr == nullptr; }

    // nullptr でなければ true を返す.
    operator bool() const noexcept { return m_ptr != nullptr; }

    // 等価比較.
    bool operator==(const MyComPtr& Other) const noexcept { return m_ptr == Other.m_ptr; }
    bool operator!=(const MyComPtr& Other) const noexcept { return m_ptr != Other.m_ptr; }

    // nullptr との比較.
    bool operator==(std::nullptr_t) const noexcept { return m_ptr == nullptr; }
    bool operator!=(std::nullptr_t) const noexcept { return m_ptr != nullptr; }

    // 現在のポインタを解放する(本家Microsoft::WRL::ComPtrのReset()と同じく引数無し.
    // 新しいポインタの所有権を移したい場合はAttach()、AddRefさせたい場合はコピー代入を使うこと).
    void Reset() noexcept {
        if (m_ptr) { m_ptr->Release(); }
        m_ptr = nullptr;
    }

    // ポインタを交換する.
    void Swap(MyComPtr& other) noexcept {
        std::swap(m_ptr, other.m_ptr);
    }

    // 既に参照カウント済みの生ポインタの所有権だけを引き取る(AddRefは行わない).
    // 関数が既にAddRef済みのポインタを生で返してくる場合など、二重カウントを避けたいときに使う.
    void Attach(T* Ptr) noexcept {
        if (m_ptr) { m_ptr->Release(); }
        m_ptr = Ptr;
    }

    // 別インターフェースへのQueryInterface. 成功時はOutへ格納しS_OKを返す.
    template<typename U>
    HRESULT As(MyComPtr<U>& Out) const {
        if (!m_ptr) { return E_POINTER; }
        // 同じ変数への変換中は参照を保持する.
        if (static_cast<const void*>(this) == static_cast<const void*>(&Out)) {
            MyComPtr<T> keep(*this);
            return keep->QueryInterface(IID_PPV_ARGS(Out.ReleaseAndGetAddressOf()));
        }
        return m_ptr->QueryInterface(IID_PPV_ARGS(Out.ReleaseAndGetAddressOf()));
    }

    // 内部ポインタのアドレスを取得する(Release()しない. 本家Microsoft::WRL::ComPtr
    // と同じ仕様. SetDescriptorHeaps等、既存の値を読み取り専用で渡す入力引数に使う想定.
    // 出力引数(IID_PPV_ARGS等で新しいポインタを書き込ませたい場合)は
    // ReleaseAndGetAddressOf()を使うこと).
    T** GetAddressOf() noexcept {
        return &m_ptr;
    }

    // 現在のポインタを解放し、そのアドレスを返す.
    T** ReleaseAndGetAddressOf() {
        if (m_ptr) { m_ptr->Release(); }
        m_ptr = nullptr; // nullptr に設定
        return &m_ptr;
    }

    // Releaseせずに内部ポインタを空にし、参照の所有権を呼び出し側へ渡す.
    T* Detach() noexcept
    {
        T* ptr = m_ptr;
        m_ptr = nullptr;
        return ptr;
    }
private:
    // COM オブジェクトの参照カウントを増加させる.
    void AddRef() {
        if (m_ptr) {
            m_ptr->AddRef();
        }
    }

    T* m_ptr; // COM オブジェクトのポインタ.
};
