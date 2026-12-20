#include "99_Utility/Assert/Assert.inl"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/12/16.
* @brief     : 診断Blobの所有参照が解放された回数を記録する.
**********************************************************************************/
class MockBlob final : public ID3DBlob
{
public:
	MockBlob() noexcept
		: m_References   { 1 }
		, m_ReleaseCount { 0 }
		, m_Message      { "shader error" }
	{
	}

	/**********************************************************
	* @brief     : 対応するインターフェイスを取得する.
	* @param[in] : Id     要求するインターフェイス.
	* @param[out]: Output 取得先.
	* @return    : HRESULT 取得結果.
	**********************************************************/
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID Id, void** Output) override
	{
		if (!Output) { return E_POINTER; }
		*Output = nullptr;
		if (Id != __uuidof(IUnknown) && Id != __uuidof(ID3DBlob)) { return E_NOINTERFACE; }
		*Output = static_cast<ID3DBlob*>(this);
		AddRef();
		return S_OK;
	}

	ULONG STDMETHODCALLTYPE AddRef() override { return ++m_References; }

	// 本体はスタックに置き、二重解放も回数で検出する.
	ULONG STDMETHODCALLTYPE Release() override
	{
		++m_ReleaseCount;
		return --m_References;
	}

	void* STDMETHODCALLTYPE GetBufferPointer() override { return m_Message; }
	SIZE_T STDMETHODCALLTYPE GetBufferSize() override { return sizeof(m_Message); }
	bool IsReleasedOnce() const noexcept { return m_ReleaseCount == 1 && m_References == 0; }

private:
	ULONG m_References;   // 残りの参照数.
	ULONG m_ReleaseCount; // 解放回数.
	char  m_Message[13];  // コンパイラの診断文.
};

int main()
{
	// 成功時にも警告のBlobが渡されることがある.
	MockBlob warning{};
	MyAssert::ErrorBlob(S_OK, &warning);
	if (!warning.IsReleasedOnce()) { return 1; }
	MyAssert::ErrorBlob(S_OK, nullptr);

	// ファイル未検出と通常の診断で例外処理の経路が異なる.
	for (const HRESULT result : { HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND), E_FAIL }) {
		MockBlob error{};
		try {
			MyAssert::ErrorBlob(result, &error);
			return 2;
		}
		catch (const std::runtime_error& exception) {
			if (!error.IsReleasedOnce()) { return 3; }
			if (result == E_FAIL && std::string_view{ exception.what() }.find("shader error") == std::string_view::npos) {
				return 4;
			}
		}
	}
	return 0;
}
