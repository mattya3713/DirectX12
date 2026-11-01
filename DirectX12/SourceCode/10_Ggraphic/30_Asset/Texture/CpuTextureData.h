#pragma once

#include "..\\..\\..\\Data\\Library\\DirectXTex\\DirectXTex\\DirectXTex.h"

#include <utility>

// GPU転送が終わるまで画素を所有する.
class CpuTextureData final
{
public:
	CpuTextureData(const DirectX::TexMetadata& Metadata, DirectX::ScratchImage Image) noexcept
		: m_Metadata{ Metadata }
		, m_Image{ std::move(Image) }
	{
	}

	CpuTextureData(const CpuTextureData&) = delete;
	CpuTextureData& operator=(const CpuTextureData&) = delete;

	const DirectX::TexMetadata& GetMetadata() const noexcept { return m_Metadata; }
	const DirectX::ScratchImage& GetImage() const noexcept { return m_Image; }

private:
	DirectX::TexMetadata m_Metadata;
	DirectX::ScratchImage m_Image;
};
