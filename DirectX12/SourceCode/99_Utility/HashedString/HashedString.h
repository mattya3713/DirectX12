#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string_view>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/09.
* @brief     : 文字列のハッシュを名前引きのキーとして保持する.
*            : デバッグ文字列は非所有のため、元の文字列の寿命に注意する.
**********************************************************************************/

class HashedString final
{
public:
	using HashID = uint32_t;

	// 文字列(string_view)からコンパイル時にハッシュを計算する.
	constexpr HashedString(std::string_view Str) noexcept
		: m_Hash       { Hash(Str) }
#if _DEBUG
		, m_DebugString{ Str }
#endif // _DEBUG.
	{
	}

	// ハッシュ値の取得.
	constexpr HashID GetHash() const noexcept { return m_Hash; }

	// ハッシュ値のみを比較し、衝突した別の文字列も等しいとみなす.
	constexpr bool operator==(const HashedString& Other) const noexcept { return m_Hash == Other.m_Hash; }
	constexpr bool operator!=(const HashedString& Other) const noexcept { return !(*this == Other); }

#if _DEBUG
	// 元の文字列を取得(デバッグビルドのみ、ログ・デバッガ表示用).
	constexpr std::string_view GetDebugString() const noexcept { return m_DebugString; }
#endif // _DEBUG.

private:
	// FNV-1aハッシュ(コンパイル時計算可能。charの符号拡張を避けるためunsigned charを経由する).
	static constexpr HashID Hash(std::string_view Str) noexcept
	{
		HashID hash{ 2166136261u };
		for (char c : Str) {
			hash ^= static_cast<HashID>(static_cast<unsigned char>(c));
			hash *= 16777619u;
		}
		return hash;
	}

private:
	HashID m_Hash; // 文字列のハッシュ値.
#if _DEBUG
	std::string_view m_DebugString; // 元の文字列(非所有).
#endif // _DEBUG
};

// std::unordered_map等のキーとして使うためのハッシュ特殊化.
namespace std {
	template<>
	struct hash<HashedString>
	{
		std::size_t operator()(const HashedString& Value) const noexcept
		{
			return static_cast<std::size_t>(Value.GetHash());
		}
	};
}
