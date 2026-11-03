#pragma once

#include <memory>
#include <typeinfo>
#include <type_traits>
#include <stdexcept>
#include <vector>
#include <utility>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2024/09/10.
* @brief     : 任意の型の値を保持する.
**********************************************************************************/

class Any
{
public:
    Any() = default;

    // 値型を受け取るコンストラクタ.
    template<typename T>
    Any(T value) : m_upHolder { std::make_unique<Holder<T>>(std::move(value)) } {}

    // 非所有ポインタを保持する.
    template<typename T>
    Any(T* value) : m_upHolder { std::make_unique<PtrHolder<T>>(value) } {}

    // std::unique_ptr<T> を受け取るコンストラクタ.
    template<typename T>
    Any(std::unique_ptr<T> value) : m_upHolder { std::make_unique<UniquePtrHolder<T>>(std::move(value)) } {}

    // std::vector<std::unique_ptr<T>> を受け取るコンストラクタ.
    template<typename T>
    Any(std::vector<std::unique_ptr<T>> value) : m_upHolder { std::make_unique<VectorUniquePtrHolder<T>>(std::move(value)) } {}

    // コピーコンストラクタ.
    Any(const Any& other) : m_upHolder { other.m_upHolder ? other.m_upHolder->Clone() : nullptr } {}

    // コピー代入演算子.
    Any& operator=(const Any& other)
    {
        if (this != &other)
        {
            m_upHolder = other.m_upHolder ? other.m_upHolder->Clone() : nullptr;
        }
        return *this;
    }

    // ムーブコンストラクタ.
    Any(Any&&) noexcept = default;
    // ムーブ代入演算子.
    Any& operator=(Any&&) noexcept = default;

    // 値を取得する.
    template<typename T>
    T& Get() const
    {
        auto* holder = dynamic_cast<Holder<std::remove_cv_t<T>>*>(m_upHolder.get());
        if (!holder) { throw std::bad_cast(); }
        return holder->value;
    }

    // 非所有ポインタを取得する.
    template<typename T>
    T* GetPtr() const
    {
        if (!m_upHolder || typeid(T*) != m_upHolder->Type())
        {
            throw std::bad_cast();
        }
        return static_cast<PtrHolder<T>*>(m_upHolder.get())->value;
    }

    // 所有ポインタを取得する.
    template<typename T>
    std::unique_ptr<T>& GetUniquePtr() const
    {
        if (!m_upHolder || typeid(std::unique_ptr<T>) != m_upHolder->Type())
        {
            throw std::bad_cast();
        }
        return static_cast<UniquePtrHolder<T>*>(m_upHolder.get())->value;
    }

    // 所有ポインタの配列を取得する.
    template<typename T>
    std::vector<std::unique_ptr<T>>& GetVector() const
    {
        if (!m_upHolder || typeid(std::vector<std::unique_ptr<T>>) != m_upHolder->Type())
        {
            throw std::bad_cast();
        }
        return static_cast<VectorUniquePtrHolder<T>*>(m_upHolder.get())->value;
    }

    // 値を保持していないか.
    bool IsNull() const noexcept { return !m_upHolder; }

private:
    struct Base
    {
        virtual ~Base() = default;
        virtual std::unique_ptr<Base> Clone() const = 0; // クローンを作成する純粋仮想関数.
        virtual const std::type_info& Type() const = 0;  // 型情報を取得する純粋仮想関数.
    };

    // 値型を保持するホルダー.
    template<typename T>
    struct Holder final : Base
    {
        explicit Holder(T value) : value { std::move(value) } {}
        std::unique_ptr<Base> Clone() const override
        {
            return std::make_unique<Holder<T>>(*this);
        }
        const std::type_info& Type() const override
        {
            return typeid(T);
        }

        // 保持する値.
        T value; 
    };

    // ポインタを非所有で保持する.
    template<typename T>
    struct PtrHolder final : Base
    {
        explicit PtrHolder(T* value) noexcept : value { value } {}
        std::unique_ptr<Base> Clone() const override
        {
            return std::make_unique<PtrHolder<T>>(value);
        }
        const std::type_info& Type() const override
        {
            return typeid(T*);
        }

        // 非所有ポインタ.
        T* value;
    };

    // std::unique_ptr<T> を保持するホルダー.
    template<typename T>
    struct UniquePtrHolder final : Base
    {
        explicit UniquePtrHolder(std::unique_ptr<T> value) noexcept : value { std::move(value) } {}
        std::unique_ptr<Base> Clone() const override
        {
            return std::make_unique<UniquePtrHolder<T>>(value ? std::make_unique<T>(*value) : nullptr);
        }
        const std::type_info& Type() const override
        {
            return typeid(std::unique_ptr<T>);
        }

        // std::unique_ptr で保持された値.
        std::unique_ptr<T> value; 
    };

    // std::vector<std::unique_ptr<T>> を保持するホルダー.
    template<typename T>
    struct VectorUniquePtrHolder final : Base
    {
        explicit VectorUniquePtrHolder(std::vector<std::unique_ptr<T>> value) noexcept : value { std::move(value) } {}

        std::unique_ptr<Base> Clone() const override
        {
            std::vector<std::unique_ptr<T>> clonedValue {};
            clonedValue.reserve(value.size());
            for (const auto& item : value)
            {
                clonedValue.push_back(item ? std::make_unique<T>(*item) : nullptr);
            }
            return std::make_unique<VectorUniquePtrHolder<T>>(std::move(clonedValue));
        }

        const std::type_info& Type() const override
        {
            return typeid(std::vector<std::unique_ptr<T>>);
        }

        // std::vector<std::unique_ptr<T>> で保持された値.
        std::vector<std::unique_ptr<T>> value;
    };


private:
    std::unique_ptr<Base> m_upHolder; // 保持値.
};