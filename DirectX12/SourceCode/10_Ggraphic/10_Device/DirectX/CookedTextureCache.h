#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <DirectXTex.h>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <cstring>
#include <string>
#include <vector>

#pragma comment(lib, "bcrypt.lib")

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : 画像から生成したテクスチャキャッシュを保存・読み込みする.
**********************************************************************************/
class CookedTextureCache final
{
public:
	CookedTextureCache() = delete;
	~CookedTextureCache() = delete;

	/**********************************************************
	* @brief     : 元画像を検証し、キャッシュを作成する.
	* @param[in] : Source    元画像のパス.
	* @param[in] : CacheRoot キャッシュ保存先の絶対パス.
	* @return    : 保存できた場合はtrue.
	**********************************************************/
	static bool Prepare(const wchar_t* Source, const wchar_t* CacheRoot) noexcept;

	/**********************************************************
	* @brief      : 元画像に対応するキャッシュを検証して読み込む.
	* @param[in]  : Source      元画像のパス.
	* @param[in]  : CacheRoot   キャッシュ保存先の絶対パス.
	* @param[out] : OutMetadata 読み込んだ画像の情報.
	* @param[out] : OutImage    読み込んだ画像.
	* @return     : 読み込めた場合はtrue.
	**********************************************************/
	static bool TryLoad(const wchar_t* Source, const wchar_t* CacheRoot, DirectX::TexMetadata& OutMetadata, DirectX::ScratchImage& OutImage) noexcept;

private:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : ファイルハンドルを閉じる.
	* @pattern   : RAII.
	**********************************************************************************/
	struct FileCloser final
	{
		HANDLE h;
		explicit FileCloser(HANDLE v) noexcept : h{ v } {}
		~FileCloser() noexcept
		{
			if (h != nullptr && h != INVALID_HANDLE_VALUE) {
				::CloseHandle(h);
			}
		}
		FileCloser(const FileCloser&) = delete;
		FileCloser& operator=(const FileCloser&) = delete;
		FileCloser(FileCloser&&) = delete;
		FileCloser& operator=(FileCloser&&) = delete;
	};

	// 所有する一時ファイルだけを消す.先に閉じてから消す.
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 一時ファイルを閉じて削除する.
	* @pattern   : RAII.
	**********************************************************************************/
	struct TempCleanup final
	{
		HANDLE h;
		std::wstring path;
		bool armed;
		TempCleanup() = delete;
		TempCleanup(HANDLE v, std::wstring p)
			: h{ v }, path{ static_cast<std::wstring&&>(p) }, armed{ v != nullptr && v != INVALID_HANDLE_VALUE } {}
		~TempCleanup() noexcept
		{
			if (!armed) {
				return;
			}
			if (h != nullptr && h != INVALID_HANDLE_VALUE) {
				::CloseHandle(h);
			}
			::DeleteFileW(path.c_str());
		}
		TempCleanup(const TempCleanup&) = delete;
		TempCleanup& operator=(const TempCleanup&) = delete;
		TempCleanup(TempCleanup&&) = delete;
		TempCleanup& operator=(TempCleanup&&) = delete;
		void close() noexcept
		{
			if (h != nullptr && h != INVALID_HANDLE_VALUE) {
				::CloseHandle(h);
				h = INVALID_HANDLE_VALUE;
			}
		}
		void dismiss() noexcept { armed = false; }
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : ハッシュアルゴリズムのハンドルを閉じる.
	* @pattern   : RAII.
	**********************************************************************************/
	struct AlgCloser final
	{
		BCRYPT_ALG_HANDLE h;
		explicit AlgCloser(BCRYPT_ALG_HANDLE v) noexcept : h{ v } {}
		~AlgCloser() noexcept
		{
			if (h != nullptr) {
				::BCryptCloseAlgorithmProvider(h, 0);
			}
		}
		AlgCloser(const AlgCloser&) = delete;
		AlgCloser& operator=(const AlgCloser&) = delete;
		AlgCloser(AlgCloser&&) = delete;
		AlgCloser& operator=(AlgCloser&&) = delete;
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : ハッシュのハンドルを破棄する.
	* @pattern   : RAII.
	**********************************************************************************/
	struct HashCloser final
	{
		BCRYPT_HASH_HANDLE h;
		explicit HashCloser(BCRYPT_HASH_HANDLE v) noexcept : h{ v } {}
		~HashCloser() noexcept
		{
			if (h != nullptr) {
				::BCryptDestroyHash(h);
			}
		}
		HashCloser(const HashCloser&) = delete;
		HashCloser& operator=(const HashCloser&) = delete;
		HashCloser(HashCloser&&) = delete;
		HashCloser& operator=(HashCloser&&) = delete;
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : キャッシュファイルに保存するヘッダー.
	**********************************************************************************/
	struct CacheHeader
	{
		char magic[8]{};                    // ファイル識別子.
		std::uint32_t version{ 0 };         // 形式のバージョン.
		std::uint32_t header_bytes{ 0 };    // ヘッダーサイズ(バイト).
		unsigned char source_sha256[32]{};  // 元画像のハッシュ.
		unsigned char dds_sha256[32]{};     // DDSデータのハッシュ.
		std::uint64_t dds_bytes{ 0 };       // DDSデータのサイズ(バイト).
		std::uint64_t decoded_bytes{ 0 };   // 展開後のサイズ(バイト).
		std::uint64_t width{ 0 };           // 画像の幅.
		std::uint64_t height{ 0 };          // 画像の高さ.
		std::uint64_t depth{ 0 };           // 画像の奥行き.
		std::uint64_t array_size{ 0 };      // 画像配列数.
		std::uint64_t mip_levels{ 0 };      // ミップ数.
		std::uint32_t misc_flags{ 0 };      // 画像の追加フラグ.
		std::uint32_t misc_flags2{ 0 };     // 画像の追加フラグ2.
		std::uint32_t dxgi_format{ 0 };     // 画素形式.
		std::uint32_t dimension{ 0 };       // テクスチャの次元.
	};

	static constexpr std::uint32_t kVersion = 1;
	static constexpr std::uint32_t kHeaderSize = 152;
	static constexpr std::size_t kMaxDdsBytes = 268435456;
	static constexpr std::size_t kMaxSourceBytes = 268435456;
	static constexpr std::size_t kHashChunk = 65536;

	// キャッシュ保存先が絶対パスか調べる.
	static bool IsAbsoluteRoot(const wchar_t* p) noexcept
	{
		if (p == nullptr || p[0] == L'\0') {
			return false;
		}
		std::size_t len{ 0 };
		while (len < 32768 && p[len] != L'\0') {
			++len;
		}
		if (len < 3 || len >= 32768) {
			return false;
		}
		const wchar_t c0{ p[0] };
		const wchar_t c1{ p[1] };
		const wchar_t c2{ p[2] };
		if (((c0 >= L'A' && c0 <= L'Z') || (c0 >= L'a' && c0 <= L'z')) && c1 == L':' && (c2 == L'\\' || c2 == L'/')) {
			return true;
		}
		if (c0 == L'\\' && c1 == L'\\') {
			return true;
		}
		return false;
	}

	/**********************************************************
	* @brief      : メモリ上のデータからSHA-256を計算する.
	* @param[in]  : data  入力データ.
	* @param[in]  : size  入力サイズ(バイト).
	* @param[out] : out32 32バイトの出力先.
	* @return     : 計算できた場合はtrue.
	**********************************************************/
	static bool Sha256Buffer(const unsigned char* data, std::size_t size, unsigned char out32[32]) noexcept
	{
		if (out32 == nullptr) {
			return false;
		}
		if (data == nullptr && size != 0) {
			return false;
		}
		BCRYPT_ALG_HANDLE alg{ nullptr };
		if (::BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) {
			return false;
		}
		AlgCloser alg_guard{ alg };
		BCRYPT_HASH_HANDLE hash{ nullptr };
		if (::BCryptCreateHash(alg_guard.h, &hash, nullptr, 0, nullptr, 0, 0) != 0) {
			return false;
		}
		HashCloser hash_guard{ hash };
		std::size_t off{ 0 };
		while (off < size) {
			std::size_t piece{ size - off };
			if (piece > kHashChunk) {
				piece = kHashChunk;
			}
			const unsigned long chunk{ static_cast<unsigned long>(piece) };
			const unsigned char* at{ data + off };
			if (chunk == 0) {
				break;
			}
			if (::BCryptHashData(hash_guard.h, const_cast<unsigned char*>(at), chunk, 0) != 0) {
				return false;
			}
			off += piece;
		}
		if (::BCryptFinishHash(hash_guard.h, out32, 32, 0) != 0) {
			return false;
		}
		return true;
	}

	/**********************************************************
	* @brief      : サイズを制限してファイルの内容を読み取る.
	* @param[in]  : path      読み取り元のパス.
	* @param[out] : out       読み取ったデータ.
	* @param[in]  : max_bytes 読み取り可能な最大サイズ(バイト).
	* @return     : 最後まで読み取れた場合はtrue.
	**********************************************************/
	static bool ReadSnapshot(const wchar_t* path, std::vector<unsigned char>& out, std::size_t max_bytes)
	{
		out.clear();
		if (path == nullptr || path[0] == L'\0') {
			return false;
		}
		HANDLE h{ ::CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
		if (h == INVALID_HANDLE_VALUE) {
			return false;
		}
		FileCloser guard{ h };
		LARGE_INTEGER size{};
		if (::GetFileSizeEx(guard.h, &size) == 0) {
			return false;
		}
		if (size.QuadPart <= 0) {
			return false;
		}
		const unsigned long long bytes{ static_cast<unsigned long long>(size.QuadPart) };
		if (bytes > static_cast<unsigned long long>(max_bytes)) {
			return false;
		}
		const std::size_t total{ static_cast<std::size_t>(bytes) };
		if (total == 0) {
			return false;
		}
		out.resize(total);
		std::size_t done{ 0 };
		while (done < total) {
			const std::size_t rest{ total - done };
			const unsigned long want{ rest > 1048576 ? 1048576UL : static_cast<unsigned long>(rest) };
			unsigned long got{ 0 };
			if (::ReadFile(guard.h, out.data() + done, want, &got, nullptr) == 0) {
				return false;
			}
			if (got == 0 || static_cast<std::size_t>(got) > rest) {
				return false;
			}
			done += static_cast<std::size_t>(got);
		}
		return done == total;
	}

	/**********************************************************
	* @brief      : 拡張子から画像形式を判定する.
	* @param[in]  : path 画像のパス.
	* @param[out] : kind WIC形式は1、TGA形式は2.
	* @return     : 対応形式の場合はtrue.
	**********************************************************/
	static bool ExtensionKind(const wchar_t* path, int& kind)
	{
		kind = 0;
		if (path == nullptr) {
			return false;
		}
		std::size_t len{ 0 };
		while (len < 32768 && path[len] != L'\0') {
			++len;
		}
		if (len == 0 || len >= 32768) {
			return false;
		}
		std::size_t dot{ len };
		for (std::size_t i{ len }; i > 0; --i) {
			const wchar_t c{ path[i - 1] };
			if (c == L'.') {
				dot = i - 1;
				break;
			}
			if (c == L'\\' || c == L'/') {
				return false;
			}
		}
		if (dot >= len || dot + 1 >= len) {
			return false;
		}
		wchar_t ext[16]{};
		const std::size_t n{ len - (dot + 1) };
		if (n == 0 || n >= 16) {
			return false;
		}
		for (std::size_t i{ 0 }; i < n; ++i) {
			wchar_t c{ path[dot + 1 + i] };
			if (c >= L'A' && c <= L'Z') {
				c = static_cast<wchar_t>(c + (L'a' - L'A'));
			}
			ext[i] = c;
		}
		ext[n] = L'\0';
		auto same = [&](const wchar_t* v) noexcept -> bool {
			std::size_t m{ 0 };
			while (m < 16 && v[m] != L'\0') {
				++m;
			}
			if (m != n) {
				return false;
			}
			for (std::size_t i{ 0 }; i < n; ++i) {
				if (ext[i] != v[i]) {
					return false;
				}
			}
			return true;
		};
		if (same(L"png") || same(L"jpg") || same(L"bmp") || same(L"sph") || same(L"spa")) {
			kind = 1;
			return true;
		}
		if (same(L"tga")) {
			kind = 2;
			return true;
		}
		return false;
	}

	/**********************************************************
	* @brief      : メモリ上の画像を読み込む.
	* @param[in]  : kind 画像形式.
	* @param[in]  : data 画像データ.
	* @param[in]  : size 画像データのサイズ(バイト).
	* @param[out] : meta 画像情報.
	* @param[out] : img  読み込んだ画像.
	* @return     : 読み込めた場合はtrue.
	**********************************************************/
	static bool DecodeMemory(int kind, const unsigned char* data, std::size_t size, DirectX::TexMetadata& meta, DirectX::ScratchImage& img)
	{
		if (data == nullptr || size == 0) {
			return false;
		}
		HRESULT hr{ E_FAIL };
		if (kind == 1) {
			hr = DirectX::LoadFromWICMemory(data, size, DirectX::WIC_FLAGS_NONE, &meta, img);
		}
		else if (kind == 2) {
			hr = DirectX::LoadFromTGAMemory(data, size, &meta, img);
		}
		else {
			return false;
		}
		return SUCCEEDED(hr);
	}

	/**********************************************************
	* @brief     : 画像情報が一致するか調べる.
	* @param[in] : a 比較する画像情報.
	* @param[in] : b 比較先の画像情報.
	* @return    : 一致する場合はtrue.
	**********************************************************/
	static bool MetaEqual(const DirectX::TexMetadata& a, const DirectX::TexMetadata& b) noexcept
	{
		if (a.width != b.width) {
			return false;
		}
		if (a.height != b.height) {
			return false;
		}
		if (a.depth != b.depth) {
			return false;
		}
		if (a.arraySize != b.arraySize) {
			return false;
		}
		if (a.mipLevels != b.mipLevels) {
			return false;
		}
		if (a.miscFlags != b.miscFlags) {
			return false;
		}
		if (a.miscFlags2 != b.miscFlags2) {
			return false;
		}
		if (a.format != b.format) {
			return false;
		}
		if (a.dimension != b.dimension) {
			return false;
		}
		return true;
	}

	/**********************************************************
	* @brief     : 画像の構成と画素が一致するか調べる.
	* @param[in] : a 比較する画像.
	* @param[in] : b 比較先の画像.
	* @return    : 一致する場合はtrue.
	**********************************************************/
	static bool ImagesEqual(const DirectX::ScratchImage& a, const DirectX::ScratchImage& b) noexcept
	{
		const std::size_t na{ a.GetImageCount() };
		const std::size_t nb{ b.GetImageCount() };
		if (na == 0 || na != nb) {
			return false;
		}
		const DirectX::Image* pa{ a.GetImages() };
		const DirectX::Image* pb{ b.GetImages() };
		if (pa == nullptr || pb == nullptr) {
			return false;
		}
		for (std::size_t i{ 0 }; i < na; ++i) {
			if (pa[i].width != pb[i].width) {
				return false;
			}
			if (pa[i].height != pb[i].height) {
				return false;
			}
			if (pa[i].format != pb[i].format) {
				return false;
			}
			if (pa[i].rowPitch != pb[i].rowPitch) {
				return false;
			}
			if (pa[i].slicePitch != pb[i].slicePitch) {
				return false;
			}
			const std::size_t bytes{ pa[i].slicePitch };
			if (bytes == 0) {
				return false;
			}
			if (pa[i].pixels == nullptr || pb[i].pixels == nullptr) {
				return false;
			}
			if (std::memcmp(pa[i].pixels, pb[i].pixels, bytes) != 0) {
				return false;
			}
		}
		return true;
	}

	/**********************************************************
	* @brief      : ハッシュを小文字の16進数に変換する.
	* @param[in]  : in32  32バイトのハッシュ.
	* @param[out] : out64 64文字の出力先(終端文字なし).
	**********************************************************/
	static void ToHexLower(const unsigned char in32[32], wchar_t out64[64]) noexcept
	{
		static const wchar_t digits[16] = { L'0', L'1', L'2', L'3', L'4', L'5', L'6', L'7', L'8', L'9', L'a', L'b', L'c', L'd', L'e', L'f' };
		for (int i{ 0 }; i < 32; ++i) {
			out64[i * 2] = digits[(in32[i] >> 4) & 0xF];
			out64[i * 2 + 1] = digits[in32[i] & 0xF];
		}
	}

	/**********************************************************
	* @brief      : 元画像のハッシュからキャッシュのパスを作る.
	* @param[in]  : root       保存先の絶対パス.
	* @param[in]  : source_sha 元画像のハッシュ(32バイト).
	* @param[in]  : kind       画像形式.
	* @param[out] : out        作成したパス.
	* @return     : 作成できた場合はtrue.
	**********************************************************/
	static bool BuildFinalPath(const wchar_t* root, const unsigned char source_sha[32], int kind, std::wstring& out)
	{
		out.clear();
		if (kind != 1 && kind != 2) {
			return false;
		}
		if (!IsAbsoluteRoot(root)) {
			return false;
		}
		std::size_t rlen{ 0 };
		while (rlen < 32768 && root[rlen] != L'\0') {
			++rlen;
		}
		if (rlen == 0 || rlen + 80 >= 32768) {
			return false;
		}
		wchar_t hex[64]{};
		ToHexLower(source_sha, hex);
		out.assign(root, rlen);
		const wchar_t last{ out[out.size() - 1] };
		if (last != L'\\' && last != L'/') {
			out.push_back(L'\\');
		}
		for (int i{ 0 }; i < 64; ++i) {
			out.push_back(hex[i]);
		}
		if (kind == 1) {
			out.append(L".wic.stex");
		}
		else {
			out.append(L".tga.stex");
		}
		if (out.size() >= 32768) {
			return false;
		}
		return true;
	}

	/**********************************************************
	* @brief     : 元画像を変換・検証してキャッシュに保存する.
	* @param[in] : Source    元画像のパス.
	* @param[in] : CacheRoot キャッシュ保存先の絶対パス.
	* @return    : 保存できた場合はtrue.
	**********************************************************/
	static bool PrepareInner(const wchar_t* Source, const wchar_t* CacheRoot)
	{
		if (Source == nullptr || CacheRoot == nullptr) {
			return false;
		}
		if (!IsAbsoluteRoot(CacheRoot)) {
			return false;
		}
		std::vector<unsigned char> src_bytes{};
		if (!ReadSnapshot(Source, src_bytes, kMaxSourceBytes)) {
			return false;
		}
		if (src_bytes.empty()) {
			return false;
		}
		unsigned char src_hash[32]{};
		if (!Sha256Buffer(src_bytes.data(), src_bytes.size(), src_hash)) {
			return false;
		}
		int kind{ 0 };
		if (!ExtensionKind(Source, kind)) {
			return false;
		}
		DirectX::TexMetadata src_meta{};
		DirectX::ScratchImage src_img{};
		if (!DecodeMemory(kind, src_bytes.data(), src_bytes.size(), src_meta, src_img)) {
			return false;
		}
		if (src_img.GetImageCount() == 0 || src_img.GetImages() == nullptr) {
			return false;
		}
		DirectX::Blob dds_blob{};
		HRESULT hr{ DirectX::SaveToDDSMemory(src_img.GetImages(), src_img.GetImageCount(), src_meta, DirectX::DDS_FLAGS_FORCE_DX10_EXT_MISC2, dds_blob) };
		if (FAILED(hr)) {
			return false;
		}
		unsigned char* dds_ptr{ static_cast<unsigned char*>(dds_blob.GetBufferPointer()) };
		const std::size_t dds_size{ dds_blob.GetBufferSize() };
		if (dds_ptr == nullptr || dds_size == 0 || dds_size > kMaxDdsBytes) {
			return false;
		}
		// DDSへの変換後も画像の構成と画素が変わらないか確かめる.
		DirectX::TexMetadata check_meta{};
		DirectX::ScratchImage check_img{};
		hr = DirectX::LoadFromDDSMemory(dds_ptr, dds_size, DirectX::DDS_FLAGS_NONE, &check_meta, check_img);
		if (FAILED(hr)) {
			return false;
		}
		if (!MetaEqual(src_meta, check_meta)) {
			return false;
		}
		if (!ImagesEqual(src_img, check_img)) {
			return false;
		}
		unsigned char dds_hash[32]{};
		if (!Sha256Buffer(dds_ptr, dds_size, dds_hash)) {
			return false;
		}
		CacheHeader header{};
		std::memcpy(header.magic, "SZTCDDS1", 8);
		header.version = kVersion;
		header.header_bytes = kHeaderSize;
		std::memcpy(header.source_sha256, src_hash, 32);
		std::memcpy(header.dds_sha256, dds_hash, 32);
		header.dds_bytes = static_cast<std::uint64_t>(dds_size);
		header.decoded_bytes = static_cast<std::uint64_t>(src_img.GetPixelsSize());
		header.width = static_cast<std::uint64_t>(src_meta.width);
		header.height = static_cast<std::uint64_t>(src_meta.height);
		header.depth = static_cast<std::uint64_t>(src_meta.depth);
		header.array_size = static_cast<std::uint64_t>(src_meta.arraySize);
		header.mip_levels = static_cast<std::uint64_t>(src_meta.mipLevels);
		header.misc_flags = static_cast<std::uint32_t>(src_meta.miscFlags);
		header.misc_flags2 = static_cast<std::uint32_t>(src_meta.miscFlags2);
		header.dxgi_format = static_cast<std::uint32_t>(src_meta.format);
		header.dimension = static_cast<std::uint32_t>(src_meta.dimension);
		if (header.decoded_bytes == 0) {
			return false;
		}
		std::wstring final_path{};
		if (!BuildFinalPath(CacheRoot, src_hash, kind, final_path)) {
			return false;
		}
		// 一時ファイルへ書き終えてからキャッシュを置き換える.
		::CreateDirectoryW(CacheRoot, nullptr);
		const unsigned long pid{ ::GetCurrentProcessId() };
		const unsigned long long tick{ ::GetTickCount64() };
		std::wstring temp_path{};
		HANDLE temp{ INVALID_HANDLE_VALUE };
		bool have_temp{ false };
		for (unsigned long attempt{ 0 }; attempt < 100; ++attempt) {
			wchar_t name[128]{};
			const int written{ ::swprintf_s(name, L"\\sztmp_%lu_%llu_%lu.tmp", pid, tick, attempt) };
			if (written <= 0) {
				return false;
			}
			std::size_t rlen{ 0 };
			while (rlen < 32768 && CacheRoot[rlen] != L'\0') {
				++rlen;
			}
			temp_path.assign(CacheRoot, rlen);
			const wchar_t last{ temp_path[temp_path.size() - 1] };
			if (last == L'\\' || last == L'/') {
				temp_path.pop_back();
			}
			temp_path.append(name);
			if (temp_path.size() >= 32768) {
				return false;
			}
			temp = ::CreateFileW(temp_path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (temp != INVALID_HANDLE_VALUE) {
				have_temp = true;
				break;
			}
			const unsigned long err{ ::GetLastError() };
			if (err != ERROR_FILE_EXISTS && err != ERROR_ALREADY_EXISTS) {
				return false;
			}
		}
		if (!have_temp || temp == INVALID_HANDLE_VALUE) {
			return false;
		}
		TempCleanup temp_guard{ temp, static_cast<std::wstring&&>(temp_path) };
		temp = INVALID_HANDLE_VALUE;
		unsigned long done{ 0 };
		if (::WriteFile(temp_guard.h, &header, sizeof(header), &done, nullptr) == 0 || done != sizeof(header)) {
			return false;
		}
		std::size_t written_bytes{ 0 };
		while (written_bytes < dds_size) {
			const std::size_t rest{ dds_size - written_bytes };
			const unsigned long want{ rest > 1048576 ? 1048576UL : static_cast<unsigned long>(rest) };
			unsigned long got{ 0 };
			if (::WriteFile(temp_guard.h, dds_ptr + written_bytes, want, &got, nullptr) == 0) {
				return false;
			}
			if (got == 0 || static_cast<std::size_t>(got) > rest) {
				return false;
			}
			written_bytes += static_cast<std::size_t>(got);
		}
		if (::FlushFileBuffers(temp_guard.h) == 0) {
			return false;
		}
		temp_guard.close();
		if (::MoveFileExW(temp_guard.path.c_str(), final_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
			return false;
		}
		temp_guard.dismiss();
		return true;
	}

	/**********************************************************
	* @brief      : キャッシュの内容を検証して読み込む.
	* @param[in]  : Source      元画像のパス.
	* @param[in]  : CacheRoot   キャッシュ保存先の絶対パス.
	* @param[out] : OutMetadata 読み込んだ画像の情報.
	* @param[out] : OutImage    読み込んだ画像.
	* @return     : 読み込めた場合はtrue.
	**********************************************************/
	static bool TryLoadInner(const wchar_t* Source, const wchar_t* CacheRoot, DirectX::TexMetadata& OutMetadata, DirectX::ScratchImage& OutImage)
	{
		if (Source == nullptr || CacheRoot == nullptr) {
			return false;
		}
		if (!IsAbsoluteRoot(CacheRoot)) {
			return false;
		}
		int kind{ 0 };
		if (!ExtensionKind(Source, kind)) {
			return false;
		}
		std::vector<unsigned char> src_bytes{};
		if (!ReadSnapshot(Source, src_bytes, kMaxSourceBytes)) {
			return false;
		}
		if (src_bytes.empty()) {
			return false;
		}
		unsigned char src_hash[32]{};
		if (!Sha256Buffer(src_bytes.data(), src_bytes.size(), src_hash)) {
			return false;
		}
		std::wstring final_path{};
		if (!BuildFinalPath(CacheRoot, src_hash, kind, final_path)) {
			return false;
		}
		HANDLE h{ ::CreateFileW(final_path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
		if (h == INVALID_HANDLE_VALUE) {
			return false;
		}
		FileCloser guard{ h };
		LARGE_INTEGER fsize{};
		if (::GetFileSizeEx(guard.h, &fsize) == 0) {
			return false;
		}
		if (fsize.QuadPart < static_cast<LONGLONG>(kHeaderSize)) {
			return false;
		}
		const unsigned long long total{ static_cast<unsigned long long>(fsize.QuadPart) };
		if (total > static_cast<unsigned long long>(kHeaderSize + kMaxDdsBytes)) {
			return false;
		}
		// キャッシュのヘッダーとサイズを先に検証する.
		CacheHeader header{};
		unsigned long got{ 0 };
		if (::ReadFile(guard.h, &header, sizeof(header), &got, nullptr) == 0 || got != sizeof(header)) {
			return false;
		}
		if (std::memcmp(header.magic, "SZTCDDS1", 8) != 0) {
			return false;
		}
		if (header.version != kVersion || header.header_bytes != kHeaderSize) {
			return false;
		}
		if (std::memcmp(header.source_sha256, src_hash, 32) != 0) {
			return false;
		}
		const unsigned long long dds_bytes{ static_cast<unsigned long long>(header.dds_bytes) };
		if (dds_bytes == 0 || dds_bytes > static_cast<unsigned long long>(kMaxDdsBytes)) {
			return false;
		}
		if (total != static_cast<unsigned long long>(kHeaderSize) + dds_bytes) {
			return false;
		}
		if (header.decoded_bytes == 0) {
			return false;
		}
		const std::size_t payload{ static_cast<std::size_t>(dds_bytes) };
		std::vector<unsigned char> dds_buf(payload);
		std::size_t done{ 0 };
		while (done < payload) {
			const std::size_t rest{ payload - done };
			const unsigned long want{ rest > 1048576 ? 1048576UL : static_cast<unsigned long>(rest) };
			unsigned long chunk{ 0 };
			if (::ReadFile(guard.h, dds_buf.data() + done, want, &chunk, nullptr) == 0) {
				return false;
			}
			if (chunk == 0 || static_cast<std::size_t>(chunk) > rest) {
				return false;
			}
			done += static_cast<std::size_t>(chunk);
		}
		if (done != payload) {
			return false;
		}
		unsigned char dds_hash[32]{};
		if (!Sha256Buffer(dds_buf.data(), dds_buf.size(), dds_hash)) {
			return false;
		}
		if (std::memcmp(header.dds_sha256, dds_hash, 32) != 0) {
			return false;
		}
		DirectX::TexMetadata local_meta{};
		DirectX::ScratchImage local_img{};
		const HRESULT hr{ DirectX::LoadFromDDSMemory(dds_buf.data(), dds_buf.size(), DirectX::DDS_FLAGS_NONE, &local_meta, local_img) };
		if (FAILED(hr)) {
			return false;
		}
		if (static_cast<std::uint64_t>(local_meta.width) != header.width) {
			return false;
		}
		if (static_cast<std::uint64_t>(local_meta.height) != header.height) {
			return false;
		}
		if (static_cast<std::uint64_t>(local_meta.depth) != header.depth) {
			return false;
		}
		if (static_cast<std::uint64_t>(local_meta.arraySize) != header.array_size) {
			return false;
		}
		if (static_cast<std::uint64_t>(local_meta.mipLevels) != header.mip_levels) {
			return false;
		}
		if (static_cast<std::uint32_t>(local_meta.miscFlags) != header.misc_flags) {
			return false;
		}
		if (static_cast<std::uint32_t>(local_meta.miscFlags2) != header.misc_flags2) {
			return false;
		}
		if (static_cast<std::uint32_t>(local_meta.format) != header.dxgi_format) {
			return false;
		}
		if (static_cast<std::uint32_t>(local_meta.dimension) != header.dimension) {
			return false;
		}
		if (static_cast<std::uint64_t>(local_img.GetPixelsSize()) != header.decoded_bytes) {
			return false;
		}
		if (local_img.GetImageCount() == 0 || local_img.GetImages() == nullptr) {
			return false;
		}
		OutMetadata = local_meta;
		OutImage = std::move(local_img);
		return true;
	}

	static_assert(sizeof(CacheHeader) == 152, "header size.");
};

inline bool CookedTextureCache::Prepare(const wchar_t* Source, const wchar_t* CacheRoot) noexcept
{
	try {
		return PrepareInner(Source, CacheRoot);
	}
	catch (...) {
		return false;
	}
}

inline bool CookedTextureCache::TryLoad(const wchar_t* Source, const wchar_t* CacheRoot, DirectX::TexMetadata& OutMetadata, DirectX::ScratchImage& OutImage) noexcept
{
	try {
		return TryLoadInner(Source, CacheRoot, OutMetadata, OutImage);
	}
	catch (...) {
		return false;
	}
}
