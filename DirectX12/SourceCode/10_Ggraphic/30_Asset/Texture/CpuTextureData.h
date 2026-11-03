#pragma once

#include <utility>

#include <DirectXTex.h>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : GPU転送までテクスチャの画素を保持する.
**********************************************************************************/
class CpuTextureData final
{
public:
	/**********************************************************
	* @brief     : テクスチャ情報と画素を受け取る.
	* @param[in] : Metadata テクスチャ情報.
	* @param[in] : Image    所有権を移す画素.
	**********************************************************/
	CpuTextureData(const DirectX::TexMetadata& Metadata, DirectX::ScratchImage Image) noexcept
		: m_Metadata{ Metadata }
		, m_Image{ std::move(Image) }
	{
	}

	CpuTextureData(const CpuTextureData&) = delete;
	CpuTextureData& operator=(const CpuTextureData&) = delete;

	// テクスチャ情報の設定.
	const DirectX::TexMetadata& GetMetadata() const noexcept { return m_Metadata; }
	// 画素の設定.
	const DirectX::ScratchImage& GetImage() const noexcept { return m_Image; }

private:
	DirectX::TexMetadata m_Metadata; // テクスチャ情報.
	DirectX::ScratchImage m_Image;   // デコード済みの画素.
};
