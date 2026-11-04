#include <cstddef>
#include <type_traits>

#include "10_Ggraphic/30_Asset/Parser/ModelData.h"

static_assert(std::is_standard_layout_v<Model::Vertex>);
static_assert(offsetof(Model::Vertex, Position) == 0);
static_assert(offsetof(Model::Vertex, Normal) == 12);
static_assert(offsetof(Model::Vertex, UV) == 24);
static_assert(offsetof(Model::Vertex, AdditionalUV) == 32);
static_assert(offsetof(Model::Vertex, BoneIndices) == 96);
static_assert(offsetof(Model::Vertex, BoneWeights) == 112);
static_assert(offsetof(Model::Vertex, SDEF_C) == 128);
static_assert(offsetof(Model::Vertex, SDEF_R0) == 140);
static_assert(offsetof(Model::Vertex, SDEF_R1) == 152);
static_assert(offsetof(Model::Vertex, Edge) == 164);
static_assert(sizeof(Model::Vertex) == 168);

static_assert(std::is_standard_layout_v<Model::MaterialForHLSL>);
static_assert(offsetof(Model::MaterialForHLSL, Diffuse) == 0);
static_assert(offsetof(Model::MaterialForHLSL, Specular) == 16);
static_assert(offsetof(Model::MaterialForHLSL, SpecularPower) == 28);
static_assert(offsetof(Model::MaterialForHLSL, Ambient) == 32);
static_assert(offsetof(Model::MaterialForHLSL, UseSphereMap) == 44);
static_assert(offsetof(Model::MaterialForHLSL, UseToonMap) == 48);
static_assert(sizeof(Model::MaterialForHLSL) == 52);
static_assert(Model::GPU_MATERIAL_SIZE % 256 == 0);

int main()
{
	return 0;
}
