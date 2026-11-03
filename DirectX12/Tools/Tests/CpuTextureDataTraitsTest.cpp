#include "10_Ggraphic/30_Asset/Texture/CpuTextureData.h"

#include <type_traits>

static_assert(!std::is_copy_constructible_v<CpuTextureData>);
static_assert(!std::is_copy_assignable_v<CpuTextureData>);
static_assert(std::is_nothrow_constructible_v<CpuTextureData, const DirectX::TexMetadata&, DirectX::ScratchImage&&>);
static_assert(std::is_same_v<decltype(std::declval<const CpuTextureData&>().GetMetadata()), const DirectX::TexMetadata&>);
static_assert(std::is_same_v<decltype(std::declval<const CpuTextureData&>().GetImage()), const DirectX::ScratchImage&>);
