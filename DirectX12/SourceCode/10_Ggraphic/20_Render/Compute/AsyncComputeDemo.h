#pragma once

#include <memory>

struct ID3D12Device;
class DirectX12;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 非同期コンピュートの実行と結果を検証する.
* @pattern   : Pimpl.
**********************************************************************************/
class AsyncComputeDemo final
{
public:
	AsyncComputeDemo() = default;
	~AsyncComputeDemo();

	AsyncComputeDemo(const AsyncComputeDemo&)            = delete;
	AsyncComputeDemo& operator=(const AsyncComputeDemo&) = delete;

	/**********************************************************
	* @brief     : コンピュート用リソースを作成する.
	* @param[in] : pDevice デバイス.
	* @param[in] : Dx12    描画基盤.
	* @return    : bool    初期化できた場合はtrue.
	**********************************************************/
	bool Initialize(ID3D12Device* pDevice, DirectX12& Dx12);

	// 毎フレーム呼ぶ(指定間隔ごとにコンピュートを実行し、完了後に検証ログを出す).
	void Tick(DirectX12& Dx12);

private:
	class Impl;
	std::shared_ptr<Impl> m_Impl; // コンピュート処理の実体.
};
